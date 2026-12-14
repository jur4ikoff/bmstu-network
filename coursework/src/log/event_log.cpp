#include "log/event_log.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <ctime>
#include <iostream>
#include <stdexcept>
#include <string>

EventLog::EventLog(const char *path)
    : _file(open(path, O_WRONLY | O_CREAT | O_APPEND | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW, 0640))
{
    check(fstat(_file.get(), &_info), "fstat(log)");
    if (!S_ISREG(_info.st_mode))
        throw std::invalid_argument("Log must be a regular file");
}

bool EventLog::is_log(const struct stat &info) const noexcept
{
    return info.st_dev == _info.st_dev && info.st_ino == _info.st_ino;
}

void EventLog::write(std::string_view event) const
{
    const auto now = time(nullptr);
    std::string line = std::to_string(now) + " pid=" + std::to_string(getpid()) + " ";
    for (const unsigned char ch : event)
        line += ch >= 32 && ch <= 126 ? static_cast<char>(ch) : '?';
    line += '\n';

    ssize_t size;
    do
    {
        size = ::write(_file.get(), line.data(), line.size());
    } while (size == -1 && errno == EINTR);
    if (size != static_cast<ssize_t>(line.size()))
        std::cerr << "Could not write complete log entry\n";
}
