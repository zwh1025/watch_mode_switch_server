#include "watch/config.h"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace watch {
namespace {

struct ValueWithLine {
    std::string value;
    int line = 0;
};

using Section = std::map<std::string, ValueWithLine>;
using Sections = std::map<std::string, Section>;

[[noreturn]] void fail(const std::string& path, int line, const std::string& message) {
    std::string prefix = path.empty() ? std::string("config") : path;
    if (line > 0) {
        prefix += ":" + std::to_string(line);
    }
    throw ConfigError(prefix + ": " + message);
}

std::string trim(std::string_view text) {
    std::size_t begin = 0;
    while (begin < text.size() &&
           std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    std::size_t end = text.size();
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

std::string strip_inline_comment(const std::string& line) {
    for (std::size_t i = 0; i < line.size(); ++i) {
        if ((line[i] == '#' || line[i] == ';') &&
            (i == 0 || std::isspace(static_cast<unsigned char>(line[i - 1])) != 0)) {
            return line.substr(0, i);
        }
    }
    return line;
}

std::int64_t parse_i64(std::string_view text, const std::string& where, std::int64_t min_value,
                       std::int64_t max_value) {
    if (text.empty()) {
        throw ConfigError(where + ": value must not be empty");
    }
    std::int64_t value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value, 10);
    if (result.ec != std::errc() || result.ptr != text.data() + text.size()) {
        throw ConfigError(where + ": expected an integer, got '" + std::string(text) + "'");
    }
    if (value < min_value || value > max_value) {
        throw ConfigError(where + ": value " + std::to_string(value) + " is outside [" +
                          std::to_string(min_value) + ", " + std::to_string(max_value) + "]");
    }
    return value;
}

std::size_t parse_size(std::string_view text, const std::string& where, std::size_t min_value,
                       std::size_t max_value) {
    const auto value = parse_i64(text, where, static_cast<std::int64_t>(min_value),
                                 static_cast<std::int64_t>(max_value));
    return static_cast<std::size_t>(value);
}


struct Argument {
    std::string name;
    std::optional<std::string> inline_value;
};

Argument split_argument(std::string_view text) {
    const auto equals = text.find('=');
    if (equals == std::string_view::npos) {
        return Argument{std::string(text), std::nullopt};
    }
    return Argument{std::string(text.substr(0, equals)),
                    std::string(text.substr(equals + 1))};
}

std::string require_value(const Argument& argument, int argc, char** argv, int& index) {
    if (argument.inline_value.has_value()) {
        if (argument.inline_value->empty()) {
            throw ConfigError("missing value for " + argument.name);
        }
        return *argument.inline_value;
    }
    if (index + 1 >= argc) {
        throw ConfigError("missing value for " + argument.name);
    }
    ++index;
    return argv[index];
}

std::optional<std::string> find_config_path(int argc, char** argv) {
    std::optional<std::string> path;
    for (int i = 1; i < argc; ++i) {
        const Argument argument = split_argument(argv[i]);
        if (argument.name != "--config") {
            continue;
        }
        if (path.has_value()) {
            throw ConfigError("--config may only be specified once");
        }
        if (argument.inline_value.has_value()) {
            if (argument.inline_value->empty()) {
                throw ConfigError("missing value for --config");
            }
            path = *argument.inline_value;
        } else {
            if (i + 1 >= argc) {
                throw ConfigError("missing value for --config");
            }
            path = argv[++i];
        }
    }
    return path;
}

void apply_sections(ServerConfig& config, const Sections& sections, const std::string& path) {
    for (const auto& [section_name, section] : sections) {
        if (section_name != "server" && section_name != "logging" &&
            section_name != "storage" && section_name != "policy" &&
            section_name != "intervals") {
            fail(path, 0, "unknown section [" + section_name + "]");
        }
        for (const auto& [key, entry] : section) {
            const std::string where = path + ":" + std::to_string(entry.line) + " [" +
                                      section_name + "] " + key;
            if (section_name == "server") {
                if (key == "bind") {
                    config.bind_address = entry.value;
                } else if (key == "port") {
                    config.port =
                        static_cast<std::uint16_t>(parse_i64(entry.value, where, 0, 65535));
                } else if (key == "max_sessions") {
                    config.max_sessions = parse_size(entry.value, where, 1, 100000);
                } else if (key == "heartbeat_timeout_sec") {
                    config.heartbeat_timeout_sec =
                        static_cast<int>(parse_i64(entry.value, where, 1, 86400));
                } else if (key == "manual_mode_ttl_sec") {
                    config.manual_mode_ttl_sec =
                        static_cast<int>(parse_i64(entry.value, where, 0, 86400));
                } else {
                    fail(path, entry.line, "unknown key [server] " + key);
                }
            } else if (section_name == "logging") {
                if (key == "level") {
                    const auto level = log_level_from_string(entry.value);
                    if (!level.has_value()) {
                        fail(path, entry.line,
                             "invalid log level '" + entry.value +
                                 "' (expected debug|info|warn|error)");
                    }
                    config.log_level = *level;
                } else if (key == "path") {
                    config.log_path = entry.value;
                } else {
                    fail(path, entry.line, "unknown key [logging] " + key);
                }
            } else if (section_name == "storage") {
                if (key == "db_path") {
                    config.db_path = entry.value;
                } else {
                    fail(path, entry.line, "unknown key [storage] " + key);
                }
            } else if (section_name == "policy") {
                if (key == "battery_low_enter") {
                    config.policy.battery_low_enter =
                        static_cast<int>(parse_i64(entry.value, where, 0, 100));
                } else if (key == "battery_low_exit") {
                    config.policy.battery_low_exit =
                        static_cast<int>(parse_i64(entry.value, where, 0, 100));
                } else if (key == "activity_high_enter") {
                    config.policy.activity_high_enter =
                        static_cast<int>(parse_i64(entry.value, where, 0, 100));
                } else if (key == "activity_high_exit") {
                    config.policy.activity_high_exit =
                        static_cast<int>(parse_i64(entry.value, where, 0, 100));
                } else if (key == "rssi_weak_enter") {
                    config.policy.rssi_weak_enter =
                        static_cast<int>(parse_i64(entry.value, where, -120, 0));
                } else if (key == "rssi_weak_exit") {
                    config.policy.rssi_weak_exit =
                        static_cast<int>(parse_i64(entry.value, where, -120, 0));
                } else if (key == "min_dwell_sec") {
                    config.policy.min_dwell_sec =
                        static_cast<int>(parse_i64(entry.value, where, 0, 3600));
                } else {
                    fail(path, entry.line, "unknown key [policy] " + key);
                }
            } else if (section_name == "intervals") {
                if (key == "normal_report") {
                    config.policy.normal_report_interval =
                        static_cast<int>(parse_i64(entry.value, where, 1, 3600));
                } else if (key == "care_report") {
                    config.policy.care_report_interval =
                        static_cast<int>(parse_i64(entry.value, where, 1, 3600));
                } else if (key == "boost_report") {
                    config.policy.boost_report_interval =
                        static_cast<int>(parse_i64(entry.value, where, 1, 3600));
                } else if (key == "normal_heartbeat") {
                    config.policy.normal_heartbeat_interval =
                        static_cast<int>(parse_i64(entry.value, where, 1, 3600));
                } else if (key == "care_heartbeat") {
                    config.policy.care_heartbeat_interval =
                        static_cast<int>(parse_i64(entry.value, where, 1, 3600));
                } else if (key == "boost_heartbeat") {
                    config.policy.boost_heartbeat_interval =
                        static_cast<int>(parse_i64(entry.value, where, 1, 3600));
                } else {
                    fail(path, entry.line, "unknown key [intervals] " + key);
                }
            } else {
                fail(path, entry.line, "unknown section [" + section_name + "]");
            }
        }
    }
}

}  // namespace

ServerConfig load_config_file(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw ConfigError("cannot open config file: " + path);
    }

    Sections sections;
    std::string current_section;
    std::string raw_line;
    int line_number = 0;

    while (std::getline(file, raw_line)) {
        ++line_number;
        std::string line = trim(strip_inline_comment(raw_line));
        if (line.empty()) {
            continue;
        }

        if (line.front() == '[') {
            if (line.back() != ']' || line.size() < 3) {
                fail(path, line_number, "malformed section header");
            }
            current_section = trim(std::string_view(line).substr(1, line.size() - 2));
            if (current_section.empty()) {
                fail(path, line_number, "section name must not be empty");
            }
            if (sections.find(current_section) != sections.end()) {
                fail(path, line_number, "duplicate section [" + current_section + "]");
            }
            sections.emplace(current_section, Section{});
            continue;
        }

        if (current_section.empty()) {
            fail(path, line_number, "key/value outside a section");
        }

        const auto equals = line.find('=');
        if (equals == std::string::npos) {
            fail(path, line_number, "expected key=value");
        }
        const std::string key = trim(std::string_view(line).substr(0, equals));
        const std::string value = trim(std::string_view(line).substr(equals + 1));
        if (key.empty()) {
            fail(path, line_number, "key must not be empty");
        }
        if (value.empty()) {
            fail(path, line_number, "value for '" + key + "' must not be empty");
        }

        Section& section = sections.at(current_section);
        if (section.find(key) != section.end()) {
            fail(path, line_number, "duplicate key '" + key + "'");
        }
        section.emplace(key, ValueWithLine{value, line_number});
    }

    ServerConfig config;
    config.config_path = path;
    apply_sections(config, sections, path);
    validate_config(config);
    return config;
}

void validate_config(const ServerConfig& config) {
    if (config.bind_address.empty()) {
        throw ConfigError("bind address must not be empty");
    }
    if (config.max_sessions == 0 || config.max_sessions > 100000) {
        throw ConfigError("max_sessions must be in [1, 100000]");
    }
    if (config.heartbeat_timeout_sec < 1 || config.heartbeat_timeout_sec > 86400) {
        throw ConfigError("heartbeat_timeout_sec must be in [1, 86400]");
    }
    if (config.manual_mode_ttl_sec < 0 || config.manual_mode_ttl_sec > 86400) {
        throw ConfigError("manual_mode_ttl_sec must be in [0, 86400]");
    }
    if (config.log_path.empty()) {
        throw ConfigError("log path must not be empty");
    }
    if (config.db_path.empty()) {
        throw ConfigError("db_path must not be empty");
    }

    const auto& policy = config.policy;
    if (policy.battery_low_enter < 0 || policy.battery_low_enter > 100 ||
        policy.battery_low_exit < 0 || policy.battery_low_exit > 100) {
        throw ConfigError("battery thresholds must be in [0, 100]");
    }
    if (policy.battery_low_exit < policy.battery_low_enter) {
        throw ConfigError("battery_low_exit must be >= battery_low_enter");
    }
    if (policy.activity_high_enter < 0 || policy.activity_high_enter > 100 ||
        policy.activity_high_exit < 0 || policy.activity_high_exit > 100) {
        throw ConfigError("activity thresholds must be in [0, 100]");
    }
    if (policy.activity_high_exit > policy.activity_high_enter) {
        throw ConfigError("activity_high_exit must be <= activity_high_enter");
    }
    if (policy.rssi_weak_enter < -120 || policy.rssi_weak_enter > 0 ||
        policy.rssi_weak_exit < -120 || policy.rssi_weak_exit > 0) {
        throw ConfigError("rssi thresholds must be in [-120, 0]");
    }
    if (policy.rssi_weak_exit < policy.rssi_weak_enter) {
        throw ConfigError("rssi_weak_exit must be >= rssi_weak_enter");
    }
    if (policy.min_dwell_sec < 0 || policy.min_dwell_sec > 3600) {
        throw ConfigError("min_dwell_sec must be in [0, 3600]");
    }
    if (policy.normal_report_interval < 1 || policy.normal_report_interval > 3600 ||
        policy.care_report_interval < 1 || policy.care_report_interval > 3600 ||
        policy.boost_report_interval < 1 || policy.boost_report_interval > 3600 ||
        policy.normal_heartbeat_interval < 1 || policy.normal_heartbeat_interval > 3600 ||
        policy.care_heartbeat_interval < 1 || policy.care_heartbeat_interval > 3600 ||
        policy.boost_heartbeat_interval < 1 || policy.boost_heartbeat_interval > 3600) {
        throw ConfigError("all report/heartbeat intervals must be in [1, 3600]");
    }
}

ServerConfig parse_command_line(int argc, char** argv) {
    const auto config_path = find_config_path(argc, argv);
    ServerConfig config;
    if (config_path.has_value()) {
        config = load_config_file(*config_path);
    }

    for (int i = 1; i < argc; ++i) {
        const Argument argument = split_argument(argv[i]);
        if (argument.name == "--config") {
            if (!argument.inline_value.has_value()) {
                ++i;
            }
            continue;
        }
        if (argument.name == "--help" || argument.name == "-h") {
            config.show_help = true;
            continue;
        }
        if (argument.name == "--check-config") {
            config.check_config = true;
            continue;
        }

        const bool known_value_option =
            argument.name == "--port" || argument.name == "--bind" ||
            argument.name == "--max-sessions" || argument.name == "--heartbeat-timeout" ||
            argument.name == "--manual-ttl" || argument.name == "--log" ||
            argument.name == "--log-level" || argument.name == "--db";
        if (!known_value_option) {
            throw ConfigError("unknown option: " + argument.name);
        }

        const std::string value = require_value(argument, argc, argv, i);
        if (argument.name == "--port") {
            config.port = static_cast<std::uint16_t>(parse_i64(value, "--port", 0, 65535));
        } else if (argument.name == "--bind") {
            config.bind_address = value;
        } else if (argument.name == "--max-sessions") {
            config.max_sessions = parse_size(value, "--max-sessions", 1, 100000);
        } else if (argument.name == "--heartbeat-timeout") {
            config.heartbeat_timeout_sec =
                static_cast<int>(parse_i64(value, "--heartbeat-timeout", 1, 86400));
        } else if (argument.name == "--manual-ttl") {
            config.manual_mode_ttl_sec =
                static_cast<int>(parse_i64(value, "--manual-ttl", 0, 86400));
        } else if (argument.name == "--log") {
            config.log_path = value;
        } else if (argument.name == "--log-level") {
            const auto level = log_level_from_string(value);
            if (!level.has_value()) {
                throw ConfigError("invalid --log-level '" + value + "'");
            }
            config.log_level = *level;
        } else if (argument.name == "--db") {
            config.db_path = value;
        } else {
            throw ConfigError("unknown option: " + argument.name);
        }
    }

    validate_config(config);
    return config;
}

void print_config(const ServerConfig& config) {
    std::cout << "[server]\n"
              << "bind=" << config.bind_address << "\n"
              << "port=" << config.port << "\n"
              << "max_sessions=" << config.max_sessions << "\n"
              << "heartbeat_timeout_sec=" << config.heartbeat_timeout_sec << "\n"
              << "manual_mode_ttl_sec=" << config.manual_mode_ttl_sec << "\n\n"
              << "[logging]\n"
              << "level=" << log_level_to_string(config.log_level) << "\n"
              << "path=" << config.log_path << "\n\n"
              << "[storage]\n"
              << "db_path=" << config.db_path << "\n\n"
              << "[policy]\n"
              << "battery_low_enter=" << config.policy.battery_low_enter << "\n"
              << "battery_low_exit=" << config.policy.battery_low_exit << "\n"
              << "activity_high_enter=" << config.policy.activity_high_enter << "\n"
              << "activity_high_exit=" << config.policy.activity_high_exit << "\n"
              << "rssi_weak_enter=" << config.policy.rssi_weak_enter << "\n"
              << "rssi_weak_exit=" << config.policy.rssi_weak_exit << "\n"
              << "min_dwell_sec=" << config.policy.min_dwell_sec << "\n\n"
              << "[intervals]\n"
              << "normal_report=" << config.policy.normal_report_interval << "\n"
              << "care_report=" << config.policy.care_report_interval << "\n"
              << "boost_report=" << config.policy.boost_report_interval << "\n"
              << "normal_heartbeat=" << config.policy.normal_heartbeat_interval << "\n"
              << "care_heartbeat=" << config.policy.care_heartbeat_interval << "\n"
              << "boost_heartbeat=" << config.policy.boost_heartbeat_interval << "\n";
}

void print_usage(const char* program_name) {
    std::cout << "Usage: " << program_name << " [options]\n"
              << "\n"
              << "Options:\n"
              << "  --config <path>            load INI configuration\n"
              << "  --port <n>                 TCP port, default 8888 (0 = ephemeral)\n"
              << "  --bind <addr>              bind address, default 0.0.0.0\n"
              << "  --max-sessions <n>         maximum concurrent sessions, default 256\n"
              << "  --heartbeat-timeout <sec>  offline timeout, default 90\n"
              << "  --manual-ttl <sec>         manual mode TTL, default 600\n"
              << "  --log <path>               log file path, default server.log\n"
              << "  --log-level <level>        debug|info|warn|error\n"
              << "  --db <path>                SQLite database path, default ./data/watch.db\n"
              << "  --check-config             validate configuration and print it\n"
              << "  -h, --help                 show this help\n";
}

}  // namespace watch
