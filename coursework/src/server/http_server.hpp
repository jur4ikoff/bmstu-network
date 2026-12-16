#pragma once

#include "http/http_handler.hpp"
#include "log/event_log.hpp"
#include "net/tcp_listener.hpp"

#include <sys/types.h>

#include <csignal>
#include <vector>

struct Config;

class HttpServer
{
public:
    explicit HttpServer(const Config &config);
    void run();

private:
    using Workers = std::vector<pid_t>;

    [[noreturn]] void run_worker(const sigset_t &signals) const;
    static void wait_for_shutdown(const sigset_t &signals, Workers &workers);
    static void stop_workers(const Workers &workers);

    TcpListener _listener;
    EventLog _log;
    HttpHandler _handler;
    unsigned int _worker_count;
    unsigned int _worker_connections;
};
