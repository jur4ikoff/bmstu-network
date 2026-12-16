#pragma once

#include "io/fd.hpp"
#include "server/connection.hpp"

#include <array>
#include <cstddef>
#include <unordered_map>

class EventLog;
class HttpHandler;
class TcpListener;

class Worker
{
public:
    Worker(const TcpListener &listener, const HttpHandler &handler, const EventLog &log,
           unsigned int max_connections);
    void run();

private:
    static std::size_t client_limit(unsigned int max_connections);
    void expire_clients();
    void watch(int fd, short filter, unsigned short flags);
    void set_accepting(bool enabled);
    void accept_clients();
    void read_request(int fd);
    void write_response(int fd);
    static std::size_t send_available(Connection &client, const char *data, std::size_t size);

    const TcpListener &_listener;
    const HttpHandler &_handler;
    const EventLog &_log;
    Fd _queue;
    const std::size_t _client_limit;
    std::unordered_map<int, Connection> _clients;
    std::array<char, 64 * 1024> _file_buffer;
    bool _accepting = true;
    bool _descriptor_pressure = false;
};
