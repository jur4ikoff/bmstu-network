cmake_minimum_required(VERSION 3.20)

project(WebServer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(webserver
    src/main.cpp
    src/http/http_handler.cpp
    src/log/event_log.cpp
    src/net/tcp_listener.cpp
    src/server/http_server.cpp
    src/server/worker.cpp
)

target_include_directories(webserver PRIVATE src)
target_compile_definitions(webserver PRIVATE DEFAULT_DOCUMENT_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/static")

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(webserver PRIVATE -Wall -Wextra -Wpedantic)
endif()
