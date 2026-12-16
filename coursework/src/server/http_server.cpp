#include "server/http_server.hpp"

#include "config/config.hpp"
#include "io/fd.hpp"
#include "server/worker.hpp"

#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <iostream>
#include <stdexcept>
#include <string>
#include <system_error>

HttpServer::HttpServer(const Config &config)
    : _listener(config.host, config.port), _log(config.log.c_str()),
      _handler(config.root.c_str(), _log), _worker_count(config.workers),
      _worker_connections(config.worker_connections) {}

void HttpServer::run()
{
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    sigaddset(&signals, SIGCHLD);
    check(sigprocmask(SIG_BLOCK, &signals, nullptr), "sigprocmask(SIG_BLOCK)");

    struct sigaction child_action{};
    child_action.sa_handler = [](int) {};
    sigemptyset(&child_action.sa_mask);
    child_action.sa_flags = SA_NOCLDSTOP;
    check(sigaction(SIGCHLD, &child_action, nullptr), "sigaction(SIGCHLD)");

    Workers workers(_worker_count);
    _log.write("server started");
    try
    {
        for (auto &worker : workers)
        {
            const pid_t pid = fork();
            check(pid, "fork");
            if (pid == 0)
            {
                run_worker(signals);
            }
            worker = pid;
        }
        wait_for_shutdown(signals, workers);
    }
    catch (...)
    {
        stop_workers(workers);
        _log.write("server stopped after worker or startup error");
        throw;
    }
    stop_workers(workers);
    _log.write("server stopped");
}

[[noreturn]] void HttpServer::run_worker(const sigset_t &signals) const
{
    try
    {
        if (std::signal(SIGINT, SIG_IGN) == SIG_ERR)
            check(-1, "signal(SIGINT)");
        check(sigprocmask(SIG_UNBLOCK, &signals, nullptr), "sigprocmask(SIG_UNBLOCK)");

        Worker worker(_listener, _handler, _log, _worker_connections);
        _log.write("worker started");
        worker.run();
        _exit(0);
    }
    catch (const std::exception &error)
    {
        _log.write(std::string("worker failed: ") + error.what());
        std::cerr << "Worker " << getpid() << ": " << error.what() << '\n';
        _exit(1);
    }
}

void HttpServer::wait_for_shutdown(const sigset_t &signals, Workers &workers)
{
    while (true)
    {
        int signal_number;
        const int error = sigwait(&signals, &signal_number);
        if (error == EINTR)
            continue;
        if (error != 0)
            throw std::system_error(error, std::generic_category(), "sigwait");
        if (signal_number == SIGINT || signal_number == SIGTERM)
            return;

        for (auto &worker : workers)
        {
            pid_t pid;
            do
            {
                pid = waitpid(worker, nullptr, WNOHANG);
            } while (pid == -1 && errno == EINTR);
            check(pid, "waitpid(WNOHANG)");
            if (pid > 0)
            {
                worker = 0;
                throw std::runtime_error("Worker " + std::to_string(pid) + " exited unexpectedly");
            }
        }
    }
}

void HttpServer::stop_workers(const Workers &workers)
{
    for (const pid_t pid : workers)
    {
        if (pid > 0)
            kill(pid, SIGTERM);
    }
    for (const pid_t pid : workers)
    {
        if (pid > 0)
        {
            while (waitpid(pid, nullptr, 0) == -1 && errno == EINTR)
            {
            }
        }
    }
}
