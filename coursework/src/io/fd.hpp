#pragma once

#include <unistd.h>

#include <cerrno>
#include <system_error>
#include <utility>

inline void check(int result, const char *operation)
{
    if (result == -1)
        throw std::system_error(errno, std::generic_category(), operation);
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
