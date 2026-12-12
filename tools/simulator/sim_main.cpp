#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include "watch/protocol.h"

namespace {

struct Options {
    std::string host = "127.0.0.1";
    std::uint16_t port = 8888;
    std::string device_id = "watch001";
    int count = 1000;
    int interval_ms = 10;
    std::string scenario = "normal";
    int reconnect_every = 0;
    bool show_help = false;
};

void print_usage(const char* program) {
    std::cout << "Usage: " << program << " [options]\n"
              << "\n"
              << "Options:\n"
              << "  --host <addr>            server address, default 127.0.0.1\n"
              << "  --port <n>               server port, default 8888\n"
              << "  --device <id>            device id, default watch001\n"
              << "  --count <n>              report count, 0 = infinite, default 1000\n"
              << "  --interval-ms <n>        interval between reports, default 10\n"
              << "  --scenario <name>        normal|low_battery|high_activity|weak_signal|mixed\n"
              << "  --reconnect-every <n>    reconnect after every n reports, 0 = never\n"
              << "  -h, --help               show this help\n";
}

int parse_int(std::string_view text, std::string_view option) {
    try {
        std::size_t consumed = 0;
        const int value = std::stoi(std::string(text), &consumed);
        if (consumed != text.size()) {
            throw std::invalid_argument("trailing characters");
        }
        return value;
    } catch (const std::exception&) {
        throw std::runtime_error("invalid value for " + std::string(option));
    }
}

Options parse_args(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        auto value = [&](std::string_view name) -> std::string_view {
            if (i + 1 >= argc) {
                throw std::runtime_error("missing value for " + std::string(name));
            }
            return argv[++i];
        };

        if (arg == "-h" || arg == "--help") {
            options.show_help = true;
        } else if (arg == "--host") {
            options.host = std::string(value(arg));
        } else if (arg == "--port") {
            const int port = parse_int(value(arg), arg);
            if (port <= 0 || port > 65535) {
                throw std::runtime_error("port must be in [1, 65535]");
            }
            options.port = static_cast<std::uint16_t>(port);
        } else if (arg == "--device") {
            options.device_id = std::string(value(arg));
        } else if (arg == "--count") {
            options.count = parse_int(value(arg), arg);
            if (options.count < 0) {
                throw std::runtime_error("count must be >= 0");
            }
        } else if (arg == "--interval-ms") {
            options.interval_ms = parse_int(value(arg), arg);
            if (options.interval_ms < 0) {
                throw std::runtime_error("interval-ms must be >= 0");
            }
        } else if (arg == "--scenario") {
            options.scenario = std::string(value(arg));
            if (options.scenario != "normal" && options.scenario != "low_battery" &&
                options.scenario != "high_activity" && options.scenario != "weak_signal" &&
                options.scenario != "mixed") {
                throw std::runtime_error("invalid scenario: " + options.scenario);
            }
        } else if (arg == "--reconnect-every") {
            options.reconnect_every = parse_int(value(arg), arg);
            if (options.reconnect_every < 0) {
                throw std::runtime_error("reconnect-every must be >= 0");
            }
        } else {
            throw std::runtime_error("unknown option: " + std::string(arg));
        }
    }
    return options;
}

bool send_all(int fd, std::string_view data) {
    std::size_t offset = 0;
    while (offset < data.size()) {
        const ssize_t n = send(fd, data.data() + offset, data.size() - offset, MSG_NOSIGNAL);
        if (n > 0) {
            offset += static_cast<std::size_t>(n);
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        return false;
    }
    return true;
}

int connect_to_server(const std::string& host, std::uint16_t port) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* result = nullptr;
    const std::string port_text = std::to_string(port);
    const int rc = getaddrinfo(host.c_str(), port_text.c_str(), &hints, &result);
    if (rc != 0) {
        std::cerr << "getaddrinfo failed: " << gai_strerror(rc) << "\n";
        return -1;
    }

    int fd = -1;
    for (int attempt = 0; attempt < 20; ++attempt) {
        for (addrinfo* item = result; item != nullptr; item = item->ai_next) {
            fd = socket(item->ai_family, item->ai_socktype, item->ai_protocol);
            if (fd < 0) {
                continue;
            }
            if (connect(fd, item->ai_addr, item->ai_addrlen) == 0) {
                break;
            }
            close(fd);
            fd = -1;
        }
        if (fd >= 0) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    freeaddrinfo(result);

    if (fd >= 0) {
        timeval timeout{};
        timeout.tv_sec = 3;
        timeout.tv_usec = 0;
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    }
    return fd;
}

class LineReader {
public:
    explicit LineReader(int fd) : fd_(fd) {}

    bool read_line(std::string& line, std::string& error) {
        while (true) {
            const auto pos = buffer_.find('\n');
            if (pos != std::string::npos) {
                line.assign(buffer_.data(), pos);
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                buffer_.erase(0, pos + 1);
                return true;
            }

            char data[1024];
            const ssize_t n = recv(fd_, data, sizeof(data), 0);
            if (n > 0) {
                buffer_.append(data, static_cast<std::size_t>(n));
                continue;
            }
            if (n == 0) {
                error = "connection closed by server";
                return false;
            }
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                error = "recv timeout";
                return false;
            }
            error = std::string("recv failed: ") + std::strerror(errno);
            return false;
        }
    }

private:
    int fd_;
    std::string buffer_;
};

std::string random_boot_id(std::mt19937& rng) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::uniform_int_distribution<int> dist(0, 15);
    std::string boot(8, '0');
    for (char& c : boot) {
        c = kHex[dist(rng)];
    }
    return boot;
}

struct Scenario {
    int battery = 90;
    int activity = 20;
    int rssi = -55;
};

Scenario scenario_for(const std::string& name, std::uint32_t seq) {
    if (name == "low_battery") {
        return Scenario{15, 10, -60};
    }
    if (name == "high_activity") {
        return Scenario{80, 85, -55};
    }
    if (name == "weak_signal") {
        return Scenario{70, 20, -90};
    }
    if (name == "mixed") {
        switch ((seq / 20U) % 4U) {
            case 0:
                return Scenario{90, 20, -55};
            case 1:
                return Scenario{15, 10, -60};
            case 2:
                return Scenario{80, 85, -55};
            default:
                return Scenario{70, 20, -90};
        }
    }
    return Scenario{90, 20, -55};
}

bool handshake(int fd, LineReader& reader, const Options& options, const std::string& boot_id,
               std::string& error) {
    watch::Hello hello;
    hello.version = watch::kProtocolVersion;
    hello.device_id = options.device_id;
    hello.firmware = "sim-0.1.0";
    hello.boot_id = boot_id;

    if (!send_all(fd, watch::encode_hello(hello))) {
        error = "failed to send HELLO";
        return false;
    }

    std::string line;
    if (!reader.read_line(line, error)) {
        return false;
    }
    const auto welcome = watch::parse_welcome(line);
    if (const auto* parse_error = std::get_if<watch::ParseError>(&welcome)) {
        error = "WELCOME parse failed: " + parse_error->code + " " + parse_error->message;
        return false;
    }
    const auto& value = std::get<watch::Welcome>(welcome);
    std::cout << "WELCOME dev=" << value.device_id
              << " mode=" << watch::to_string(value.mode)
              << " interval=" << value.interval << "s\n";
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);
    std::cout << std::unitbuf;

    Options options;
    try {
        options = parse_args(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << "argument error: " << error.what() << "\n\n";
        print_usage(argv[0]);
        return 2;
    }

    if (options.show_help) {
        print_usage(argv[0]);
        return 0;
    }

    std::mt19937 rng(static_cast<std::uint32_t>(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    const std::string boot_id = random_boot_id(rng);

    int fd = connect_to_server(options.host, options.port);
    if (fd < 0) {
        std::cerr << "cannot connect to " << options.host << ":" << options.port << "\n";
        return 1;
    }
    std::cout << "connected to " << options.host << ":" << options.port << " as "
              << options.device_id << "\n";

    LineReader reader(fd);
    std::string error;
    if (!handshake(fd, reader, options, boot_id, error)) {
        std::cerr << "handshake failed: " << error << "\n";
        close(fd);
        return 1;
    }

    std::uint32_t seq = 0;
    std::uint32_t steps = 0;
    int sent = 0;
    int acked = 0;
    int failed = 0;
    watch::Mode last_mode = watch::Mode::Normal;
    std::int64_t last_cmd_id = 0;

    for (int i = 0; options.count == 0 || i < options.count; ++i) {
        ++seq;
        ++sent;

        const Scenario scenario = scenario_for(options.scenario, seq);
        steps += static_cast<std::uint32_t>(rng() % 4);

        watch::Report report;
        report.device_id = options.device_id;
        report.boot_id = boot_id;
        report.seq = seq;
        report.timestamp = std::chrono::duration_cast<std::chrono::seconds>(
                               std::chrono::system_clock::now().time_since_epoch())
                               .count();
        report.battery = scenario.battery;
        report.temp_x10 = 240 + static_cast<int>(rng() % 80);
        report.humi_x10 = 450 + static_cast<int>(rng() % 120);
        report.heart_rate = 72 + static_cast<int>(seq % 20);
        report.steps = steps;
        report.activity = scenario.activity;
        report.rssi = scenario.rssi;
        report.flags = 0x02;  // simulated heart rate
        report.cmd_id = last_cmd_id;

        if (!send_all(fd, watch::encode_report(report))) {
            std::cerr << "send failed at seq=" << seq << "\n";
            ++failed;
            break;
        }

        bool got_ack = false;
        std::string line;
        for (int attempt = 0; attempt < 3 && !got_ack; ++attempt) {
            if (!reader.read_line(line, error)) {
                std::cerr << "read failed at seq=" << seq << ": " << error << "\n";
                ++failed;
                break;
            }

            const auto ack = watch::parse_ack(line);
            if (const auto* parse_error = std::get_if<watch::ParseError>(&ack)) {
                const auto command = watch::parse_command(line);
                if (const auto* cmd = std::get_if<watch::Command>(&command)) {
                    last_cmd_id = cmd->id;
                    std::cout << "CMD id=" << cmd->id << " mode=" << watch::to_string(cmd->mode)
                              << " interval=" << cmd->interval << "s reason=" << cmd->reason
                              << "\n";
                    continue;
                }
                std::cerr << "bad response at seq=" << seq << ": " << parse_error->code << " "
                          << parse_error->message << "\n";
                ++failed;
                break;
            }

            const auto& value = std::get<watch::Ack>(ack);
            ++acked;
            got_ack = true;
            if (value.mode != last_mode) {
                std::cout << "mode changed -> " << watch::to_string(value.mode)
                          << " interval=" << value.interval << "s\n";
                last_mode = value.mode;
            }
        }

        if (!got_ack && failed > 0) {
            break;
        }

        if (options.reconnect_every > 0 && (i + 1) % options.reconnect_every == 0) {
            close(fd);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            fd = connect_to_server(options.host, options.port);
            if (fd < 0) {
                std::cerr << "reconnect failed\n";
                ++failed;
                break;
            }
            LineReader new_reader(fd);
            reader = std::move(new_reader);
            if (!handshake(fd, reader, options, boot_id, error)) {
                std::cerr << "re-handshake failed: " << error << "\n";
                ++failed;
                break;
            }
        }

        if (options.interval_ms > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(options.interval_ms));
        }
    }

    std::cout << "done: sent=" << sent << " acked=" << acked << " failed=" << failed << "\n";
    close(fd);
    return failed == 0 ? 0 : 1;
}
