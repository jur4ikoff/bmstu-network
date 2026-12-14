#pragma once

#include "http/http_handler.hpp"
#include "io/fd.hpp"

#include <sys/types.h>

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>

struct Connection
{
    using Clock = std::chrono::steady_clock;

    explicit Connection(Fd fd) : socket(std::move(fd)) {}
    Fd socket;
    std::string input;
    std::optional<HttpResponse> response;
    std::size_t output_sent = 0;
    off_t file_sent = 0;
    Clock::time_point deadline = Clock::now() + std::chrono::seconds(10);
};
