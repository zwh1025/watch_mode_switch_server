#include "watch/cli.h"

#include "watch/logger.h"

#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cctype>
#include <cstring>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace watch {
namespace {

void console_write(std::string_view text) {
    std::lock_guard<std::mutex> lock(console_mutex());
    std::cout << text << std::flush;
}

std::string trim(std::string_view text) {    std::size_t begin = 0;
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

std::string lowercase(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

std::string uppercase(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    return out;
}

std::vector<std::string> split_words(const std::string& line) {
    std::istringstream stream(line);
    std::vector<std::string> words;
    std::string word;
    while (stream >> word) {
        words.push_back(word);
    }
    return words;
}

bool valid_device_id(std::string_view text) {
    if (text.empty() || text.size() > 32) {
        return false;
    }
    for (char c : text) {
        const bool ok = std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' ||
                        c == '-' || c == '.';
        if (!ok) {
            return false;
        }
    }
    return true;
}

std::optional<int> parse_limit(const std::string& text) {
    try {
        std::size_t consumed = 0;
        const int value = std::stoi(text, &consumed);
        if (consumed != text.size() || value < 1 || value > 1000) {
            return std::nullopt;
        }
        return value;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

std::shared_ptr<CliRequest> invalid_request(std::string message) {
    auto request = std::make_shared<CliRequest>();
    request->type = CliCommandType::Invalid;
    request->parse_error = std::move(message);
    return request;
}

}  // namespace

CliQueue::CliQueue() {
    event_fd_ = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (event_fd_ < 0) {
        throw std::runtime_error(std::string("eventfd failed: ") + std::strerror(errno));
    }
}

CliQueue::~CliQueue() {
    if (event_fd_ >= 0) {
        ::close(event_fd_);
    }
}

void CliQueue::push(std::shared_ptr<CliRequest> request) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push(std::move(request));
    }
    const std::uint64_t value = 1;
    const ssize_t ignored = write(event_fd_, &value, sizeof(value));
    (void)ignored;
}

std::shared_ptr<CliRequest> CliQueue::pop() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (queue_.empty()) {
        return nullptr;
    }
    auto request = queue_.front();
    queue_.pop();
    return request;
}

void CliQueue::drain() {
    std::uint64_t value = 0;
    while (true) {
        const ssize_t n = read(event_fd_, &value, sizeof(value));
        if (n > 0) {
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
}

CliShell::CliShell(Submit submit) : submit_(std::move(submit)) {}

CliShell::~CliShell() {
    stop();
}

void CliShell::start() {
    if (running_.exchange(true)) {
        return;
    }
    thread_ = std::thread(&CliShell::run, this);
}

void CliShell::stop() {
    running_.store(false);
    if (thread_.joinable()) {
        thread_.join();
    }
}

void CliShell::run() {
    const bool interactive = isatty(STDIN_FILENO) != 0;
    std::string buffer;

    if (interactive) {
        console_write("watch> ");
    }

    while (running_.load()) {
        pollfd descriptor{STDIN_FILENO, POLLIN, 0};
        const int ready = poll(&descriptor, 1, 200);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (ready == 0) {
            continue;
        }
        if ((descriptor.revents & POLLIN) == 0) {
            if ((descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
                break;
            }
            continue;
        }

        char data[1024];
        const ssize_t n = read(STDIN_FILENO, data, sizeof(data));
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (n == 0) {
            break;
        }
        buffer.append(data, static_cast<std::size_t>(n));

        std::size_t newline = 0;
        while ((newline = buffer.find('\n')) != std::string::npos) {
            const std::string line = buffer.substr(0, newline);
            buffer.erase(0, newline + 1);
            handle_line(line);
            if (!running_.load()) {
                return;
            }
        }

        if (interactive) {
            console_write("watch> ");
        }
    }
}

void CliShell::handle_line(const std::string& line) {
    auto request = parse_cli_line(line);
    if (request->type == CliCommandType::Invalid) {
        if (!request->parse_error.empty()) {
            console_write("error: " + request->parse_error + "\n");
        }
        return;
    }

    try {
        submit_(request);
    } catch (const std::exception& error) {
        console_write("error: " + std::string(error.what()) + "\n");
        return;
    }

    std::unique_lock<std::mutex> lock(request->mutex);
    const bool completed =
        request->cv.wait_for(lock, std::chrono::seconds(5), [&] { return request->done; });
    if (!completed) {
        console_write("error: server did not respond in time\n");
        return;
    }

    if (!request->response.empty()) {
        std::string output = request->response;
        if (output.back() != '\n') {
            output.push_back('\n');
        }
        console_write(output);
    }
    if (request->type == CliCommandType::Quit) {
        running_.store(false);
    }
}

std::shared_ptr<CliRequest> parse_cli_line(const std::string& line) {
    const std::string cleaned = trim(line);
    if (cleaned.empty()) {
        return invalid_request("");
    }

    const auto words = split_words(cleaned);
    if (words.empty()) {
        return invalid_request("");
    }

    const std::string command = lowercase(words[0]);
    if (command == "help") {
        if (words.size() != 1) {
            return invalid_request("help takes no arguments");
        }
        auto request = std::make_shared<CliRequest>();
        request->type = CliCommandType::Help;
        return request;
    }

    if (command == "stats") {
        if (words.size() != 1) {
            return invalid_request("stats takes no arguments");
        }
        auto request = std::make_shared<CliRequest>();
        request->type = CliCommandType::Stats;
        return request;
    }

    if (command == "quit" || command == "exit" || command == "shutdown") {
        if (words.size() != 1) {
            return invalid_request(command + " takes no arguments");
        }
        auto request = std::make_shared<CliRequest>();
        request->type = CliCommandType::Quit;
        return request;
    }

    if (command == "list") {
        auto request = std::make_shared<CliRequest>();
        request->type = CliCommandType::List;
        if (words.size() > 2) {
            return invalid_request("usage: list [limit]");
        }
        if (words.size() == 2) {
            const auto limit = parse_limit(words[1]);
            if (!limit.has_value()) {
                return invalid_request("limit must be in [1, 1000]");
            }
            request->limit = *limit;
        }
        return request;
    }

    if (command == "show") {
        if (words.size() < 2 || words.size() > 3) {
            return invalid_request("usage: show <device_id> [limit]");
        }
        if (!valid_device_id(words[1])) {
            return invalid_request("invalid device id");
        }
        auto request = std::make_shared<CliRequest>();
        request->type = CliCommandType::Show;
        request->device_id = words[1];
        if (words.size() == 3) {
            const auto limit = parse_limit(words[2]);
            if (!limit.has_value()) {
                return invalid_request("limit must be in [1, 1000]");
            }
            request->limit = *limit;
        }
        return request;
    }

    if (command == "mode") {
        if (words.size() != 3) {
            return invalid_request("usage: mode <device_id> <NORMAL|CARE|BOOST>");
        }
        if (!valid_device_id(words[1])) {
            return invalid_request("invalid device id");
        }
        const auto mode = mode_from_string(uppercase(words[2]));
        if (!mode.has_value()) {
            return invalid_request("invalid mode, expected NORMAL|CARE|BOOST");
        }
        auto request = std::make_shared<CliRequest>();
        request->type = CliCommandType::Mode;
        request->device_id = words[1];
        request->mode = *mode;
        return request;
    }

    if (command == "auto") {
        if (words.size() != 2) {
            return invalid_request("usage: auto <device_id>");
        }
        if (!valid_device_id(words[1])) {
            return invalid_request("invalid device id");
        }
        auto request = std::make_shared<CliRequest>();
        request->type = CliCommandType::Auto;
        request->device_id = words[1];
        return request;
    }

    return invalid_request("unknown command '" + words[0] + "', type help");
}

void complete_cli(CliRequest& request, bool success, std::string response) {
    {
        std::lock_guard<std::mutex> lock(request.mutex);
        request.done = true;
        request.success = success;
        request.response = std::move(response);
    }
    request.cv.notify_one();
}

const char* cli_command_name(CliCommandType type) {
    switch (type) {
        case CliCommandType::Help:
            return "help";
        case CliCommandType::List:
            return "list";
        case CliCommandType::Show:
            return "show";
        case CliCommandType::Mode:
            return "mode";
        case CliCommandType::Auto:
            return "auto";
        case CliCommandType::Stats:
            return "stats";
        case CliCommandType::Quit:
            return "quit";
        case CliCommandType::Invalid:
            return "invalid";
    }
    return "invalid";
}

std::string cli_help_text() {
    return "Commands:\n"
           "  help                                  show this help\n"
           "  list [limit]                          list known devices\n"
           "  show <device_id> [limit]              show recent reports\n"
           "  mode <device_id> <NORMAL|CARE|BOOST>  set manual mode\n"
           "  auto <device_id>                      return to automatic policy\n"
           "  stats                                 server and database statistics\n"
           "  quit                                  graceful shutdown";
}

}  // namespace watch
