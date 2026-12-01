#include <arpa/inet.h>
#include <sys/event.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>

#include <cerrno>
#include <csignal>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>

static void check(int result, const char *operation)
{
    if (result == -1)
    {
        throw std::system_error(errno, std::generic_category(), operation);
    }
}

static void nonblocking(int fd)
{
    const int flags = fcntl(fd, F_GETFL);
    check(flags, "fcntl(F_GETFL)");
    check(fcntl(fd, F_SETFL, flags | O_NONBLOCK), "fcntl(F_SETFL)");
}

class Fd
{
public:
    explicit Fd(int fd) : _fd(fd)
    {
        check(fd, "create file descriptor");
    }

    ~Fd()
    {
        if (_fd != -1)
            close(_fd);
    }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    Fd(Fd &&other) noexcept : _fd(std::exchange(other._fd, -1)) {}
    int get() const noexcept { return _fd; }

private:
    int _fd;
};

class TcpListener
{
public:
    TcpListener(const char *host, std::uint16_t port) : _socket(socket(AF_INET, SOCK_STREAM, 0))
    {
        const int enabled = 1;
        check(setsockopt(fd(), SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled)), "setsockopt");
        nonblocking(fd());

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        if (inet_pton(AF_INET, host, &address.sin_addr) != 1)
        {
            throw std::invalid_argument("Invalid IPv4 address");
        }

        check(bind(fd(), reinterpret_cast<sockaddr *>(&address), sizeof(address)), "bind");
        check(listen(fd(), 128), "listen");
    }

    int fd() const noexcept { return _socket.get(); }

private:
    Fd _socket;
};

class HttpHandler
{
public:
    std::string handle(const std::string &request) const
    {
        std::istringstream line(request.substr(0, request.find("\r\n")));
        std::string method, target, version, extra;
        std::string status = "200 OK";
        std::string body = "<!doctype html><h1>Server works!</h1>";
        std::string headers;

        if (!(line >> method >> target >> version) || (line >> extra) || (version != "HTTP/1.1" && version != "HTTP/1.0"))
        {
            status = "400 Bad Request";
            body = "<h1>Bad request</h1>";
        }
        else if (method != "GET" && method != "HEAD")
        {
            status = "405 Method Not Allowed";
            body = "<h1>Method not allowed</h1>";
            headers = "Allow: GET, HEAD\r\n";
        }
        else if (target != "/")
        {
            status = "404 Not Found";
            body = "<h1>Not Found</h1>";
        }

        std::cout << method << ' ' << target << " -> " << status << '\n';
        return "HTTP/1.1 " + status + "\r\n"
                                      "Content-Type: text/html; charset=utf-8\r\n"
                                      "Content-Length: " +
               std::to_string(body.size()) + "\r\n"
                                             "Connection: close\r\n" +
               headers + "\r\n" +
               (method == "HEAD" ? std::string{} : body);
    }
};

struct Connection
{
    explicit Connection(Fd fd) : socket(std::move(fd)) {}
    Fd socket;
    std::string input;
    std::string output;
    std::size_t sent = 0;
};

class Worker
{
public:
    Worker(const TcpListener &listener, const HttpHandler &handler)
        : _listener(listener), _handler(handler), _queue(kqueue())
    {
        watch(_listener.fd(), EVFILT_READ, EV_ADD);
    }

    void run()
    {
        struct kevent events[64];

        while (true)
        {
            const int count = kevent(_queue.get(), nullptr, 0, events, 64, nullptr);

            if (count == -1 && errno == EINTR)
            {
                continue;
            }
            check(count, "kevent(wait)");

            for (int i = 0; i < count; i++)
            {
                const auto &event = events[i];
                const int fd = static_cast<int>(event.ident);

                if (fd == _listener.fd())
                {
                    if (event.flags & EV_ERROR)
                    {
                        throw std::system_error(
                            static_cast<int>(event.data),
                            std::generic_category(), "listener event");
                    }
                    accept_clients();
                    continue;
                }

                if (!_clients.contains(fd))
                {
                    continue;
                }
                try
                {
                    if (event.flags & EV_ERROR)
                    {
                        throw std::system_error(
                            static_cast<int>(event.data),
                            std::generic_category(), "client event");
                    }

                    if (event.filter == EVFILT_READ)
                    {
                        read_request(fd);
                    }
                    else if (event.filter == EVFILT_WRITE)
                    {
                        write_response(fd);
                    }
                }
                catch (const std::exception &error)
                {
                    std::cerr << "Client " << fd << ": " << error.what() << '\n';
                    _clients.erase(fd);
                }
            }
        }
    }

private:
    void watch(int fd, short filter, unsigned short flags)
    {
        struct kevent event;
        EV_SET(&event, fd, filter, flags, 0, 0, nullptr);
        check(kevent(_queue.get(), &event, 1, nullptr, 0, nullptr), "kevent(change)");
    }

    void accept_clients()
    {
        while (true)
        {
            const int fd = accept(_listener.fd(), nullptr, nullptr);
            if (fd == -1)
            {
                if (errno == EINTR || errno == ECONNABORTED)
                {
                    continue;
                }
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    return;
                }
                check(fd, "accept");
            }

            Fd socket(fd);
            nonblocking(fd);
            _clients.try_emplace(fd, std::move(socket));
            watch(fd, EVFILT_READ, EV_ADD);
        }
    }

    void read_request(int fd)
    {
        auto &client = _clients.at(fd);
        char buffer[4096];

        while (true)
        {
            const ssize_t n = recv(fd, buffer, sizeof(buffer), 0);
            if (n == -1)
            {
                if (errno == EINTR)
                {
                    continue;
                }
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    return;
                }
                throw std::system_error(errno, std::generic_category(), "recv");
            }
            if (n == 0)
            {
                _clients.erase(fd);
                return;
            }

            client.input.append(buffer, static_cast<std::size_t>(n));
            const auto end = client.input.find("\r\n\r\n");
            const auto header_size =
                end == std::string::npos ? client.input.size() : end + 4;
            if (header_size > 16 * 1024)
                throw std::runtime_error("Headers exceed 16 KiB");

            if (end != std::string::npos)
            {
                client.output = _handler.handle(client.input);
                watch(fd, EVFILT_READ, EV_DELETE);
                watch(fd, EVFILT_WRITE, EV_ADD);
                return;
            }
        }
    }

    void write_response(int fd)
    {
        auto &client = _clients.at(fd);
        while (client.sent < client.output.size())
        {
            const ssize_t n = send(
                fd, client.output.data() + client.sent,
                client.output.size() - client.sent, 0);
            if (n == -1)
            {
                if (errno == EINTR)
                {
                    continue;
                }
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    return;
                }
                throw std::system_error(errno, std::generic_category(), "send");
            }

            if (n == 0)
            {
                throw std::runtime_error("send made no progress");
            }
            client.sent += static_cast<std::size_t>(n);
        }
        _clients.erase(fd);
    }

    const TcpListener &_listener;
    const HttpHandler &_handler;
    Fd _queue;
    std::unordered_map<int, Connection> _clients;
};

class HttpServer
{
public:
    HttpServer(const char *host, std::uint16_t port) : _listener(host, port) {}
    void run()
    {
        Worker worker(_listener, _handler);
        worker.run();
    }

private:
    TcpListener _listener;
    HttpHandler _handler;
};

int main()
{
    std::signal(SIGPIPE, SIG_IGN);

    try
    {
        HttpServer server("127.0.0.1", 8080);
        std::cout << "Listening on http://127.0.0.1:8080\n";
        server.run();
    }
    catch (const std::exception &error)
    {
        std::cerr << "Server failed: " << error.what() << '\n';
        return 1;
    }
}
