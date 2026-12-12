#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "watch/policy.h"

namespace watch {

struct ServerConfig {
    std::string bind_address = "0.0.0.0";
    std::uint16_t port = 8888;
    std::size_t max_sessions = 256;
    std::size_t max_frame_size = 512;
    int heartbeat_timeout_sec = 90;
    std::string log_path = "server.log";
    PolicyConfig policy;
    bool show_help = false;
};

ServerConfig parse_command_line(int argc, char** argv);

void print_usage(const char* program_name);

}  // namespace watch
