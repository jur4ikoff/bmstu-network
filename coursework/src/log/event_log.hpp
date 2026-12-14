#pragma once

#include "io/fd.hpp"

#include <sys/stat.h>

#include <string_view>

class EventLog
{
public:
    explicit EventLog(const char *path);
    bool is_log(const struct stat &info) const noexcept;
    void write(std::string_view event) const;

private:
    Fd _file;
    struct stat _info{};
};
