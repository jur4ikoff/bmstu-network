#pragma once

#include "config/config.hpp"
#include "io/fd.hpp"

#include <cstdint>

class TcpListener
{
public:
    TcpListener(const Config::ListenAddress &host, std::uint16_t port);
    int fd() const noexcept { return _socket.get(); }

private:
    Fd _socket;
};
