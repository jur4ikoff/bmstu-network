#pragma once

#include "io/fd.hpp"

#include <fcntl.h>

inline void nonblocking(int fd)
{
    const int flags = fcntl(fd, F_GETFL);
    check(flags, "fcntl(F_GETFL)");
    check(fcntl(fd, F_SETFL, flags | O_NONBLOCK), "fcntl(F_SETFL)");
}
