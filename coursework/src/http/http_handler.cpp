#include "http/http_handler.hpp"

#include "log/event_log.hpp"

#include <fcntl.h>
#include <sys/stat.h>

#include <cerrno>
#include <sstream>
#include <utility>

HttpHandler::HttpHandler(const char *document_root, const EventLog &log)
    : _root(open(document_root, O_RDONLY | O_DIRECTORY | O_CLOEXEC)), _log(log) {}

HttpResponse HttpHandler::handle(std::string_view request) const
{
    std::istringstream line(std::string(request.substr(0, request.find("\r\n"))));
    std::string method, target, version, extra;
    const bool valid = (line >> method >> target >> version) && !(line >> extra) &&
                       (version == "HTTP/1.1" || version == "HTTP/1.0");
    const bool head = method == "HEAD";
    const std::string description = method.substr(0, 20) + " " + target.substr(0, 512);

    auto error = [&](std::string_view status, std::string_view extra_headers = {}) {
        _log.write(description + " -> " + std::string(status));
        const std::string body = std::string(status) + "\n";
        std::string output = headers(status, "text/plain; charset=utf-8", body.size(), extra_headers);
        if (!head)
            output += body;
        return HttpResponse{std::move(output), std::nullopt};
    };

    if (!valid)
        return error("400 Bad Request");
    if (method != "GET" && !head)
        return error("405 Method Not Allowed", "Allow: GET, HEAD\r\n");

    const auto path = decode_path(std::string_view(target).substr(0, target.find('?')));
    if (!path)
        return error("400 Bad Request");

    std::optional<Fd> directory;
    int parent = _root.get();
    std::size_t start = 1;
    while (true)
    {
        const auto slash = path->find('/', start);
        const std::string name = path->substr(start, slash - start);
        if (name.empty() || name.front() == '.')
            return error("403 Forbidden");

        struct stat info{};
        if (fstatat(parent, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) == -1)
            return error(file_error(errno));
        if (S_ISLNK(info.st_mode))
            return error("403 Forbidden");

        if (slash != std::string::npos)
        {
            if (!S_ISDIR(info.st_mode))
                return error("404 Not Found");
            const int fd = openat(parent, name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (fd == -1)
                return error(file_error(errno));
            directory.emplace(fd);
            parent = fd;
            start = slash + 1;
            continue;
        }

        if (!S_ISREG(info.st_mode) || _log.is_log(info))
            return error("403 Forbidden");
        const int fd = openat(parent, name.c_str(), O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
        if (fd == -1)
            return error(file_error(errno));
        Fd file(fd);
        if (fstat(fd, &info) == -1)
            return error(file_error(errno));
        if (!S_ISREG(info.st_mode) || _log.is_log(info))
            return error("403 Forbidden");

        _log.write(description + " -> 200 OK");
        auto output = headers("200 OK", content_type(name), info.st_size);
        if (head)
            return {std::move(output), std::nullopt};
        return {std::move(output), std::move(file), info.st_size};
    }
}

int HttpHandler::hex_digit(char ch)
{
    if (ch >= '0' && ch <= '9')
        return ch - '0';
    if (ch >= 'a' && ch <= 'f')
        return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F')
        return ch - 'A' + 10;
    return -1;
}

std::optional<std::string> HttpHandler::decode_path(std::string_view target)
{
    if (target.empty() || target.front() != '/' || target.size() > 4096)
        return std::nullopt;
    std::string path;
    for (std::size_t i = 0; i < target.size(); ++i)
    {
        unsigned char ch = target[i];
        if (ch == '%')
        {
            if (i + 2 >= target.size())
                return std::nullopt;
            const int high = hex_digit(target[i + 1]);
            const int low = hex_digit(target[i + 2]);
            if (high == -1 || low == -1)
                return std::nullopt;
            ch = static_cast<unsigned char>(16 * high + low);
            i += 2;
        }
        if (ch < 32 || ch == 127 || ch == '\\')
            return std::nullopt;
        path += static_cast<char>(ch);
    }
    return path == "/" ? "/index.html" : path;
}

std::string_view HttpHandler::file_error(int code)
{
    if (code == ENOENT || code == ENOTDIR || code == ENAMETOOLONG)
        return "404 Not Found";
    if (code == EACCES || code == EPERM || code == ELOOP)
        return "403 Forbidden";
    return "500 Internal Server Error";
}

std::string_view HttpHandler::content_type(std::string_view name)
{
    if (name.ends_with(".html") || name.ends_with(".htm")) return "text/html; charset=utf-8";
    if (name.ends_with(".css")) return "text/css; charset=utf-8";
    if (name.ends_with(".js")) return "text/javascript; charset=utf-8";
    if (name.ends_with(".txt")) return "text/plain; charset=utf-8";
    if (name.ends_with(".png")) return "image/png";
    if (name.ends_with(".jpg") || name.ends_with(".jpeg")) return "image/jpeg";
    if (name.ends_with(".svg")) return "image/svg+xml";
    return "application/octet-stream";
}

std::string HttpHandler::headers(std::string_view status, std::string_view type, off_t size,
                                 std::string_view extra_headers)
{
    std::string result = "HTTP/1.1 ";
    result += status;
    result += "\r\nContent-Type: ";
    result += type;
    result += "\r\nContent-Length: " + std::to_string(size) + "\r\n";
    result += "Connection: close\r\nX-Content-Type-Options: nosniff\r\n";
    result += extra_headers;
    result += "\r\n";
    return result;
}
