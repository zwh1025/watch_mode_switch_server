#include "watch/config.h"

#include <charconv>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace watch {
namespace {

std::uint64_t parse_unsigned(std::string_view text, std::string_view option) {
    if (text.empty()) {
        throw std::runtime_error("missing value for " + std::string(option));
    }
    std::uint64_t value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value, 10);
    if (result.ec != std::errc() || result.ptr != text.data() + text.size()) {
        throw std::runtime_error("invalid value for " + std::string(option));
    }
    return value;
}

std::string_view require_value(int argc, char** argv, int& index, std::string_view option) {
    if (index + 1 >= argc) {
        throw std::runtime_error("missing value for " + std::string(option));
    }
    ++index;
    return argv[index];
}

}  // namespace

ServerConfig parse_command_line(int argc, char** argv) {
    ServerConfig config;

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            config.show_help = true;
        } else if (arg == "--port") {
            const auto value = parse_unsigned(require_value(argc, argv, i, arg), arg);
            if (value > 65535) {
                throw std::runtime_error("port must be in [0, 65535]");
            }
            config.port = static_cast<std::uint16_t>(value);
        } else if (arg == "--bind") {
            const auto value = require_value(argc, argv, i, arg);
            if (value.empty()) {
                throw std::runtime_error("bind address must not be empty");
            }
            config.bind_address = std::string(value);
        } else if (arg == "--max-sessions") {
            const auto value = parse_unsigned(require_value(argc, argv, i, arg), arg);
            if (value == 0 || value > 100000) {
                throw std::runtime_error("max-sessions must be in [1, 100000]");
            }
            config.max_sessions = static_cast<std::size_t>(value);
        } else if (arg == "--heartbeat-timeout") {
            const auto value = parse_unsigned(require_value(argc, argv, i, arg), arg);
            if (value == 0 || value > 86400) {
                throw std::runtime_error("heartbeat-timeout must be in [1, 86400]");
            }
            config.heartbeat_timeout_sec = static_cast<int>(value);
        } else if (arg == "--log") {
            const auto value = require_value(argc, argv, i, arg);
            if (value.empty()) {
                throw std::runtime_error("log path must not be empty");
            }
            config.log_path = std::string(value);
        } else {
            throw std::runtime_error("unknown option: " + std::string(arg));
        }
    }

    return config;
}

void print_usage(const char* program_name) {
    std::cout << "Usage: " << program_name << " [options]\n"
              << "\n"
              << "Options:\n"
              << "  --port <n>                 TCP port, default 8888 (0 = ephemeral)\n"
              << "  --bind <addr>              bind address, default 0.0.0.0\n"
              << "  --max-sessions <n>         maximum concurrent sessions, default 256\n"
              << "  --heartbeat-timeout <sec>  offline timeout, default 90\n"
              << "  --log <path>               log file path, default server.log\n"
              << "  -h, --help                 show this help\n";
}

}  // namespace watch
