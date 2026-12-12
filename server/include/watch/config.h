#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

#include "watch/logger.h"
#include "watch/policy.h"

namespace watch {

struct ServerConfig {
    std::string bind_address = "0.0.0.0";
    std::uint16_t port = 8888;
    std::size_t max_sessions = 256;
    int heartbeat_timeout_sec = 90;
    int manual_mode_ttl_sec = 600;

    std::string log_path = "server.log";
    LogLevel log_level = LogLevel::Info;

    std::string db_path = "./data/watch.db";
    PolicyConfig policy;

    bool show_help = false;
    bool check_config = false;
    std::string config_path;
};

class ConfigError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

ServerConfig load_config_file(const std::string& path);
ServerConfig parse_command_line(int argc, char** argv);
void validate_config(const ServerConfig& config);
void print_config(const ServerConfig& config);
void print_usage(const char* program_name);

}  // namespace watch
