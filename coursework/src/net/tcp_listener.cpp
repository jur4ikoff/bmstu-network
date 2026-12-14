#include "net/tcp_listener.hpp"

#include "net/socket_options.hpp"

#include <sys/socket.h>

#include <cerrno>
#include <string>
#include <system_error>

TcpListener::TcpListener(const Config::ListenAddress &host, std::uint16_t port)
    : _socket(socket(AF_INET, SOCK_STREAM, 0))
{
    const int enabled = 1;
    check(setsockopt(fd(), SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled)), "setsockopt");
    nonblocking(fd());

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr = host.address;

    if (bind(fd(), reinterpret_cast<sockaddr *>(&address), sizeof(address)) == -1)
    {
        const int error = errno;
        throw std::system_error(error, std::generic_category(),
                                "bind " + host.text + ":" + std::to_string(port));
    }
    check(listen(fd(), 128), "listen");
}
