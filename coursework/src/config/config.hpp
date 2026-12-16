#pragma once

#include <arpa/inet.h>

#include <charconv>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

struct Config
{
    struct ListenAddress
    {
        std::string text;
        in_addr address{};
    };

    ListenAddress host{"127.0.0.1", {htonl(INADDR_LOOPBACK)}};
    std::uint16_t port = 8080;
    unsigned int workers = 4;
    unsigned int worker_connections = 256;
    std::string root;
    std::string log = ".webserver.log";
};

namespace config_detail
{
inline std::uint16_t parse_port(std::string_view value)
{
    unsigned int port = 0;
    const auto end = value.data() + value.size();
    const auto result = std::from_chars(value.data(), end, port);
    if (result.ec != std::errc{} || result.ptr != end || port == 0 || port > 65535)
        throw std::invalid_argument("Port must be between 1 and 65535");
    return static_cast<std::uint16_t>(port);
}

inline Config::ListenAddress parse_host(const char *value)
{
    Config::ListenAddress host{value};
    if (inet_pton(AF_INET, value, &host.address) != 1)
        throw std::invalid_argument("Invalid IPv4 address: " + host.text);
    return host;
}

inline unsigned int parse_positive(std::string_view value, const char *error)
{
    unsigned int number = 0;
    const auto end = value.data() + value.size();
    const auto result = std::from_chars(value.data(), end, number);
    if (result.ec != std::errc{} || result.ptr != end || number == 0)
        throw std::invalid_argument(error);
    return number;
}
}

inline Config parse_config(int argc, char **argv, const char *default_root)
{
    Config config;
    config.root = default_root;
    if (argc > 1 && argv[1][0] != '-')
    {
        if (argc > 4)
            throw std::invalid_argument("Expected at most three positional arguments");
        config.root = argv[1];
        if (argc > 2)
            config.port = config_detail::parse_port(argv[2]);
        if (argc > 3)
            config.log = argv[3];
    }
    else
    {
        bool host_set = false;
        bool port_set = false;
        bool workers_set = false;
        bool worker_connections_set = false;
        for (int i = 1; i < argc; ++i)
        {
            const std::string_view option(argv[i]);
            if (option != "--host" && option != "--port" && option != "--root" &&
                option != "--log" && option != "--workers" && option != "--worker-connections")
                throw std::invalid_argument("Unknown option: " + std::string(option));
            if (++i == argc || argv[i][0] == '\0' || std::string_view(argv[i]).starts_with("--"))
                throw std::invalid_argument("Missing value for " + std::string(option));

            const char *value = argv[i];
            if (option == "--host")
            {
                if (host_set)
                    throw std::invalid_argument("--host can only be specified once");
                config.host = config_detail::parse_host(value);
                host_set = true;
            }
            else if (option == "--port")
            {
                if (port_set)
                    throw std::invalid_argument("--port can only be specified once");
                config.port = config_detail::parse_port(value);
                port_set = true;
            }
            else if (option == "--workers")
            {
                if (workers_set)
                    throw std::invalid_argument("--workers can only be specified once");
                config.workers = config_detail::parse_positive(value, "Worker count must be a positive integer");
                workers_set = true;
            }
            else if (option == "--worker-connections")
            {
                if (worker_connections_set)
                    throw std::invalid_argument("--worker-connections can only be specified once");
                config.worker_connections = config_detail::parse_positive(
                    value, "Connection limit per worker must be a positive integer");
                worker_connections_set = true;
            }
            else if (option == "--root")
                config.root = value;
            else
                config.log = value;
        }
    }
    return config;
}
