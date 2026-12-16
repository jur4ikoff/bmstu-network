#include "server/worker.hpp"

#include "http/http_handler.hpp"
#include "log/event_log.hpp"
#include "net/socket_options.hpp"
#include "net/tcp_listener.hpp"

#include <sys/event.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

Worker::Worker(const TcpListener &listener, const HttpHandler &handler, const EventLog &log,
               unsigned int max_connections)
    : _listener(listener), _handler(handler), _log(log), _queue(kqueue()),
      _client_limit(client_limit(max_connections))
{
    watch(_listener.fd(), EVFILT_READ, EV_ADD);
    struct kevent timer;
    EV_SET(&timer, 0, EVFILT_TIMER, EV_ADD, 0, 1000, nullptr);
    check(kevent(_queue.get(), &timer, 1, nullptr, 0, nullptr), "kevent(timer)");
}

void Worker::run()
{
    constexpr int max_events = 64;
    struct kevent events[max_events];

    while (true)
    {
        const int count = kevent(_queue.get(), nullptr, 0, events, max_events, nullptr);

        if (count == -1 && errno == EINTR)
        {
            continue;
        }
        check(count, "kevent(wait)");

        bool listener_ready = false;
        bool timer_ready = false;
        for (int i = 0; i < count; i++)
        {
            const auto &event = events[i];
            const int fd = static_cast<int>(event.ident);

            if (event.filter == EVFILT_TIMER)
            {
                timer_ready = true;
                continue;
            }

            if (fd == _listener.fd())
            {
                if (event.flags & EV_ERROR)
                {
                    throw std::system_error(
                        static_cast<int>(event.data),
                        std::generic_category(), "listener event");
                }
                listener_ready = true;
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
                _log.write("client fd=" + std::to_string(fd) + ": " + error.what());
                _clients.erase(fd);
            }
        }
        if (timer_ready)
        {
            expire_clients();
            _descriptor_pressure = false;
        }
        if (!_accepting && !_descriptor_pressure && _clients.size() < _client_limit)
        {
            set_accepting(true);
        }
        if (listener_ready && _accepting)
            accept_clients();
    }
}

std::size_t Worker::client_limit(unsigned int max_connections)
{
    struct rlimit limits{};
    check(getrlimit(RLIMIT_NOFILE, &limits), "getrlimit(RLIMIT_NOFILE)");
    constexpr rlim_t reserved = 16;
    if (limits.rlim_cur < reserved + 2)
        throw std::runtime_error("File descriptor limit is too low");
    return std::min<rlim_t>(max_connections, (limits.rlim_cur - reserved) / 2);
}

void Worker::expire_clients()
{
    const auto now = Connection::Clock::now();
    std::erase_if(_clients, [&](const auto &entry) {
        if (entry.second.deadline > now)
            return false;
        _log.write("client fd=" + std::to_string(entry.first) + " timed out");
        return true;
    });
}

void Worker::watch(int fd, short filter, unsigned short flags)
{
    struct kevent event;
    EV_SET(&event, fd, filter, flags, 0, 0, nullptr);
    check(kevent(_queue.get(), &event, 1, nullptr, 0, nullptr), "kevent(change)");
}

void Worker::set_accepting(bool enabled)
{
    watch(_listener.fd(), EVFILT_READ, enabled ? EV_ENABLE : EV_DISABLE);
    _accepting = enabled;
}

void Worker::accept_clients()
{
    for (int i = 0; i < 32; ++i)
    {
        if (_clients.size() == _client_limit)
        {
            set_accepting(false);
            return;
        }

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
            if (errno == EMFILE || errno == ENFILE)
            {
                set_accepting(false);
                _descriptor_pressure = true;
                return;
            }
            check(fd, "accept");
        }

        Fd socket(fd);
        nonblocking(fd);
        const int send_buffer = 64 * 1024;
        check(setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &send_buffer, sizeof(send_buffer)),
              "setsockopt(SO_SNDBUF)");
        _clients.try_emplace(fd, std::move(socket));
        watch(fd, EVFILT_READ, EV_ADD);
    }
}

void Worker::read_request(int fd)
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
            client.response.emplace(_handler.handle(client.input));
            client.input = {};
            client.deadline = Connection::Clock::now() + std::chrono::seconds(15);
            watch(fd, EVFILT_READ, EV_DELETE);
            watch(fd, EVFILT_WRITE, EV_ADD);
            return;
        }
    }
}

void Worker::write_response(int fd)
{
    auto &client = _clients.at(fd);
    const auto &response = *client.response;
    if (client.output_sent < response.output.size())
    {
        client.output_sent += send_available(client, response.output.data() + client.output_sent,
                                             response.output.size() - client.output_sent);
        if (client.output_sent < response.output.size())
            return;
    }

    if (client.file_sent < response.file_size)
    {
        // Send at most one chunk per event so large files cannot monopolize the worker.
        const auto length = std::min<off_t>(_file_buffer.size(), response.file_size - client.file_sent);
        ssize_t n;
        do
        {
            n = pread(response.file->get(), _file_buffer.data(), length, client.file_sent);
        } while (n == -1 && errno == EINTR);
        if (n == -1)
            throw std::system_error(errno, std::generic_category(), "pread");
        if (n == 0)
            throw std::runtime_error("File shrank during transfer");
        client.file_sent += send_available(client, _file_buffer.data(), n);
        if (client.file_sent < response.file_size)
            return;
    }

    _clients.erase(fd);
}

std::size_t Worker::send_available(Connection &client, const char *data, std::size_t size)
{
    ssize_t n;
    do
    {
        n = send(client.socket.get(), data, size, 0);
    } while (n == -1 && errno == EINTR);
    if (n == -1 && (errno == EAGAIN || errno == EWOULDBLOCK))
        return 0;
    if (n == -1)
        throw std::system_error(errno, std::generic_category(), "send");
    if (n == 0)
        throw std::runtime_error("send made no progress");
    client.deadline = Connection::Clock::now() + std::chrono::seconds(15);
    return static_cast<std::size_t>(n);
}
