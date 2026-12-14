#include "config/config.hpp"
#include "server/http_server.hpp"

#include <csignal>
#include <exception>
#include <iostream>

int main(int argc, char **argv)
{
    std::signal(SIGPIPE, SIG_IGN);

    try
    {
        const auto config = parse_config(argc, argv, DEFAULT_DOCUMENT_ROOT);
        HttpServer server(config);
        std::cout << "Listening on http://" << config.host.text << ':' << config.port << std::endl;
        server.run();
    }
    catch (const std::exception &error)
    {
        std::cerr << "Server failed: " << error.what() << '\n';
        return 1;
    }
}
