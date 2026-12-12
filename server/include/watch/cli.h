#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

#include "watch/protocol.h"

namespace watch {

enum class CliCommandType {
    Help,
    List,
    Show,
    Mode,
    Auto,
    Stats,
    Quit,
    Invalid,
};

struct CliRequest {
    CliCommandType type = CliCommandType::Invalid;
    std::string device_id;
    Mode mode = Mode::Normal;
    int limit = 20;
    std::string parse_error;

    std::mutex mutex;
    std::condition_variable cv;
    bool done = false;
    bool success = false;
    std::string response;
};

class CliQueue {
public:
    CliQueue();
    ~CliQueue();

    CliQueue(const CliQueue&) = delete;
    CliQueue& operator=(const CliQueue&) = delete;

    int fd() const { return event_fd_; }
    void push(std::shared_ptr<CliRequest> request);
    std::shared_ptr<CliRequest> pop();
    void drain();

private:
    int event_fd_ = -1;
    std::mutex mutex_;
    std::queue<std::shared_ptr<CliRequest>> queue_;
};

class CliShell {
public:
    using Submit = std::function<void(std::shared_ptr<CliRequest>)>;

    explicit CliShell(Submit submit);
    ~CliShell();

    CliShell(const CliShell&) = delete;
    CliShell& operator=(const CliShell&) = delete;

    void start();
    void stop();

private:
    void run();
    void handle_line(const std::string& line);

    Submit submit_;
    std::atomic<bool> running_{false};
    std::thread thread_;
};

std::shared_ptr<CliRequest> parse_cli_line(const std::string& line);
void complete_cli(CliRequest& request, bool success, std::string response);
const char* cli_command_name(CliCommandType type);
std::string cli_help_text();

}  // namespace watch
