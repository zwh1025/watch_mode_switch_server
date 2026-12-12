#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

#include "watch/config.h"
#include "watch/logger.h"
#include "watch/policy.h"
#include "watch/protocol.h"
#include "watch/session.h"

namespace watch {

class EpollServer {
public:
    EpollServer(ServerConfig config, Logger& logger);
    ~EpollServer();

    EpollServer(const EpollServer&) = delete;
    EpollServer& operator=(const EpollServer&) = delete;

    bool start(std::string& error);
    void run();
    void stop();

    std::uint16_t port() const { return port_; }
    bool running() const { return running_.load(); }

private:
    void handle_accept();
    bool handle_read(Session& session);
    bool handle_write(Session& session);
    bool process_line(Session& session, const std::string& line);
    bool dispatch_frame(Session& session, const Frame& frame);
    bool send_frame(Session& session, const std::string& frame);
    bool send_error(Session& session, std::uint32_t seq, const std::string& code,
                    const std::string& message);
    bool reply_error(Session& session, std::uint32_t seq, const std::string& code,
                     const std::string& message);
    bool flush_output(Session& session);

    void handle_timer();
    void handle_signal();
    void handle_wakeup();

    void close_session(int fd, const std::string& reason);

    bool add_fd(int fd, std::uint32_t events);
    bool mod_fd(int fd, std::uint32_t events);
    void del_fd(int fd);

    std::int64_t unix_now_sec() const;
    std::uint64_t monotonic_now_ms() const;

    ServerConfig config_;
    Logger& logger_;

    int listener_fd_ = -1;
    int epoll_fd_ = -1;
    int timer_fd_ = -1;
    int signal_fd_ = -1;
    int wakeup_fd_ = -1;
    std::uint16_t port_ = 0;

    std::unordered_map<int, std::unique_ptr<Session>> sessions_;
    std::atomic<bool> running_{false};
};

}  // namespace watch
