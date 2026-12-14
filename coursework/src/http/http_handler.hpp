#pragma once

#include "io/fd.hpp"

#include <sys/types.h>

#include <optional>
#include <string>
#include <string_view>

class EventLog;

struct HttpResponse
{
    std::string output;
    std::optional<Fd> file;
    off_t file_size = 0;
};

class HttpHandler
{
public:
    HttpHandler(const char *document_root, const EventLog &log);
    HttpResponse handle(std::string_view request) const;

private:
    static int hex_digit(char ch);
    static std::optional<std::string> decode_path(std::string_view target);
    static std::string_view file_error(int code);
    static std::string_view content_type(std::string_view name);
    static std::string headers(std::string_view status, std::string_view type, off_t size,
                               std::string_view extra_headers = {});

    Fd _root;
    const EventLog &_log;
};
