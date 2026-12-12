#include "watch/epoll_server.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <signal.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/timerfd.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace watch {
namespace {

bool set_nonblocking(int fd) {
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        return false;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

bool set_cloexec(int fd) {
    const int flags = fcntl(fd, F_GETFD, 0);
    if (flags < 0) {
        return false;
    }
    return fcntl(fd, F_SETFD, flags | FD_CLOEXEC) == 0;
}

void close_fd(int& fd) {
    if (fd >= 0) {
        ::close(fd);
        fd = -1;
    }
}

std::string errno_text(const char* prefix) {
    return std::string(prefix) + ": " + std::strerror(errno);
}

}  // namespace

EpollServer::EpollServer(ServerConfig config, Logger& logger)
    : config_(std::move(config)), logger_(logger) {}

EpollServer::~EpollServer() {
    if (running_.load()) {
        stop();
    }
    for (auto& entry : sessions_) {
        ::close(entry.first);
    }
    sessions_.clear();
    close_fd(listener_fd_);
    close_fd(epoll_fd_);
    close_fd(timer_fd_);
    close_fd(signal_fd_);
    close_fd(wakeup_fd_);
}

bool EpollServer::start(std::string& error) {
    if (listener_fd_ >= 0) {
        error = "server already started";
        return false;
    }

    auto fail = [&](const std::string& message) {
        error = message;
        close_fd(listener_fd_);
        close_fd(epoll_fd_);
        close_fd(timer_fd_);
        close_fd(signal_fd_);
        close_fd(wakeup_fd_);
        return false;
    };

    listener_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listener_fd_ < 0) {
        return fail(errno_text("socket"));
    }
    if (!set_nonblocking(listener_fd_) || !set_cloexec(listener_fd_)) {
        return fail(errno_text("fcntl(listener)"));
    }

    int yes = 1;
    if (setsockopt(listener_fd_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) != 0) {
        return fail(errno_text("setsockopt(SO_REUSEADDR)"));
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(config_.port);
    if (config_.bind_address == "0.0.0.0") {
        address.sin_addr.s_addr = INADDR_ANY;
    } else if (inet_pton(AF_INET, config_.bind_address.c_str(), &address.sin_addr) != 1) {
        return fail("invalid bind address: " + config_.bind_address);
    }

    if (bind(listener_fd_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        return fail(errno_text("bind"));
    }
    if (listen(listener_fd_, SOMAXCONN) != 0) {
        return fail(errno_text("listen"));
    }

    socklen_t address_len = sizeof(address);
    if (getsockname(listener_fd_, reinterpret_cast<sockaddr*>(&address), &address_len) != 0) {
        return fail(errno_text("getsockname"));
    }
    port_ = ntohs(address.sin_port);

    epoll_fd_ = epoll_create1(EPOLL_CLOEXEC);
    if (epoll_fd_ < 0) {
        return fail(errno_text("epoll_create1"));
    }
    if (!add_fd(listener_fd_, EPOLLIN)) {
        return fail(errno_text("epoll_ctl(listener)"));
    }

    timer_fd_ = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    if (timer_fd_ < 0) {
        return fail(errno_text("timerfd_create"));
    }
    itimerspec timer{};
    timer.it_value.tv_sec = 1;
    timer.it_interval.tv_sec = 1;
    if (timerfd_settime(timer_fd_, 0, &timer, nullptr) != 0) {
        return fail(errno_text("timerfd_settime"));
    }
    if (!add_fd(timer_fd_, EPOLLIN)) {
        return fail(errno_text("epoll_ctl(timerfd)"));
    }

    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTERM);
    if (pthread_sigmask(SIG_BLOCK, &mask, nullptr) != 0) {
        return fail("pthread_sigmask failed");
    }
    signal_fd_ = signalfd(-1, &mask, SFD_NONBLOCK | SFD_CLOEXEC);
    if (signal_fd_ < 0) {
        return fail(errno_text("signalfd"));
    }
    if (!add_fd(signal_fd_, EPOLLIN)) {
        return fail(errno_text("epoll_ctl(signalfd)"));
    }

    wakeup_fd_ = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (wakeup_fd_ < 0) {
        return fail(errno_text("eventfd"));
    }
    if (!add_fd(wakeup_fd_, EPOLLIN)) {
        return fail(errno_text("epoll_ctl(eventfd)"));
    }

    running_.store(true);
    logger_.info("listening on " + config_.bind_address + ":" + std::to_string(port_));
    return true;
}

void EpollServer::run() {
    if (epoll_fd_ < 0) {
        return;
    }

    std::array<epoll_event, 64> events{};
    while (running_.load()) {
        const int ready = epoll_wait(epoll_fd_, events.data(), events.size(), -1);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            logger_.error(errno_text("epoll_wait"));
            break;
        }

        for (int i = 0; i < ready; ++i) {
            const int fd = events[static_cast<std::size_t>(i)].data.fd;
            const std::uint32_t flags = events[static_cast<std::size_t>(i)].events;

            if (fd == listener_fd_) {
                handle_accept();
                continue;
            }
            if (fd == timer_fd_) {
                handle_timer();
                continue;
            }
            if (fd == signal_fd_) {
                handle_signal();
                continue;
            }
            if (fd == wakeup_fd_) {
                handle_wakeup();
                continue;
            }

            auto it = sessions_.find(fd);
            if (it == sessions_.end()) {
                continue;
            }
            if ((flags & (EPOLLERR | EPOLLHUP | EPOLLRDHUP)) != 0U) {
                close_session(fd, "peer closed");
                continue;
            }

            if ((flags & EPOLLIN) != 0U) {
                if (!handle_read(*it->second)) {
                    continue;
                }
            }

            it = sessions_.find(fd);
            if (it == sessions_.end()) {
                continue;
            }
            if ((flags & EPOLLOUT) != 0U) {
                handle_write(*it->second);
            }
        }
    }

    running_.store(false);
}

void EpollServer::stop() {
    running_.store(false);
    if (wakeup_fd_ >= 0) {
        const std::uint64_t value = 1;
        const ssize_t ignored = write(wakeup_fd_, &value, sizeof(value));
        (void)ignored;
    }
}

void EpollServer::handle_accept() {
    while (true) {
        sockaddr_in peer{};
        socklen_t peer_len = sizeof(peer);
        const int fd = accept(listener_fd_, reinterpret_cast<sockaddr*>(&peer), &peer_len);
        if (fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            logger_.warn(errno_text("accept"));
            break;
        }

        if (sessions_.size() >= config_.max_sessions) {
            logger_.warn("rejecting connection: max sessions reached");
            ::close(fd);
            continue;
        }

        if (!set_nonblocking(fd) || !set_cloexec(fd)) {
            logger_.warn(errno_text("fcntl(client)"));
            ::close(fd);
            continue;
        }

        int yes = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
        setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &yes, sizeof(yes));

        char ip[INET_ADDRSTRLEN] = {};
        const char* result = inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof(ip));
        const std::string peer_ip = result != nullptr ? std::string(result) : std::string("unknown");
        const std::uint16_t peer_port = ntohs(peer.sin_port);

        if (!add_fd(fd, EPOLLIN | EPOLLRDHUP)) {
            logger_.warn(errno_text("epoll_ctl(client)"));
            ::close(fd);
            continue;
        }

        auto session = std::make_unique<Session>(fd, peer_ip, peer_port, monotonic_now_ms(),
                                                 config_.policy);
        logger_.info("new connection " + peer_ip + ":" + std::to_string(peer_port));
        sessions_.emplace(fd, std::move(session));
    }
}

bool EpollServer::handle_read(Session& session) {
    const int fd = session.fd();
    std::array<char, 4096> buffer{};

    while (true) {
        const ssize_t n = recv(fd, buffer.data(), buffer.size(), 0);
        if (n > 0) {
            session.add_bytes_in(static_cast<std::uint64_t>(n));
            session.touch(monotonic_now_ms());

            std::string line;
            auto status = session.input().feed(
                std::string_view(buffer.data(), static_cast<std::size_t>(n)), line);
            while (true) {
                if (status == LineBuffer::Status::NeedMore) {
                    break;
                }
                if (status == LineBuffer::Status::TooLong) {
                    if (!reply_error(session, 0, "FRAME_TOO_LONG", "frame exceeds 512 bytes")) {
                        return false;
                    }
                } else {
                    if (!process_line(session, line)) {
                        return false;
                    }
                }
                status = session.input().next(line);
            }
        } else if (n == 0) {
            close_session(fd, "peer closed");
            return false;
        } else {
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            close_session(fd, errno_text("recv"));
            return false;
        }
    }

    return true;
}

bool EpollServer::handle_write(Session& session) {
    return flush_output(session);
}

bool EpollServer::process_line(Session& session, const std::string& line) {
    const auto parsed = parse_frame(line);
    if (const auto* error = std::get_if<ParseError>(&parsed)) {
        return reply_error(session, 0, error->code, error->message);
    }
    return dispatch_frame(session, std::get<Frame>(parsed));
}

bool EpollServer::dispatch_frame(Session& session, const Frame& frame) {
    if (frame.type == "HELLO") {
        const auto parsed = parse_hello(frame.raw);
        if (const auto* error = std::get_if<ParseError>(&parsed)) {
            return reply_error(session, 0, error->code, error->message);
        }
        const auto& hello = std::get<Hello>(parsed);
        if (session.handshaked() && session.device_id() != hello.device_id) {
            return reply_error(session, 0, "DEVICE_MISMATCH",
                               "device id does not match existing session");
        }

        session.set_device_id(hello.device_id);
        session.set_boot_id(hello.boot_id);
        session.set_handshaked(true);
        session.set_mode(session.policy().current_mode());
        session.set_interval(session.policy().interval_for(session.policy().current_mode()));

        Welcome welcome;
        welcome.device_id = hello.device_id;
        welcome.mode = session.policy().current_mode();
        welcome.interval = session.policy().interval_for(welcome.mode);
        welcome.server_time = unix_now_sec();
        if (!send_frame(session, encode_welcome(welcome))) {
            return false;
        }

        logger_.info("HELLO " + hello.device_id + " fw=" + hello.firmware + " boot=" +
                     hello.boot_id);
        return true;
    }

    if (frame.type == "RPT") {
        const auto parsed = parse_report(frame.raw);
        if (const auto* error = std::get_if<ParseError>(&parsed)) {
            return reply_error(session, 0, error->code, error->message);
        }
        const auto& report = std::get<Report>(parsed);
        if (!session.handshaked()) {
            return reply_error(session, report.seq, "NOT_HANDSHAKED", "send HELLO first");
        }
        if (session.device_id() != report.device_id || session.boot_id() != report.boot_id) {
            return reply_error(session, report.seq, "DEVICE_MISMATCH",
                               "device id or boot id does not match session");
        }

        const auto decision = session.policy().evaluate(report, unix_now_sec());
        session.set_mode(decision.mode);
        session.set_interval(decision.report_interval);
        session.set_last_seq(report.seq);

        Ack ack;
        ack.seq = report.seq;
        ack.mode = decision.mode;
        ack.interval = decision.report_interval;
        ack.server_time = unix_now_sec();
        if (!send_frame(session, encode_ack(ack))) {
            return false;
        }

        logger_.info("RPT " + report.device_id + " seq=" + std::to_string(report.seq) +
                     " bat=" + std::to_string(report.battery) +
                     " hr=" + std::to_string(report.heart_rate) +
                     " mode=" + to_string(decision.mode) +
                     (decision.changed ? " (changed)" : ""));
        return true;
    }

    if (frame.type == "HBT") {
        const auto parsed = parse_heartbeat(frame.raw);
        if (const auto* error = std::get_if<ParseError>(&parsed)) {
            return reply_error(session, 0, error->code, error->message);
        }
        const auto& heartbeat = std::get<Heartbeat>(parsed);
        if (!session.handshaked()) {
            return reply_error(session, heartbeat.seq, "NOT_HANDSHAKED", "send HELLO first");
        }
        if (session.device_id() != heartbeat.device_id ||
            session.boot_id() != heartbeat.boot_id) {
            return reply_error(session, heartbeat.seq, "DEVICE_MISMATCH",
                               "device id or boot id does not match session");
        }

        Ack ack;
        ack.seq = heartbeat.seq;
        ack.mode = session.mode();
        ack.interval = session.interval();
        ack.server_time = unix_now_sec();
        return send_frame(session, encode_ack(ack));
    }

    if (frame.type == "EVT") {
        const auto parsed = parse_event(frame.raw);
        if (const auto* error = std::get_if<ParseError>(&parsed)) {
            return reply_error(session, 0, error->code, error->message);
        }
        const auto& event = std::get<Event>(parsed);
        if (!session.handshaked()) {
            return reply_error(session, event.seq, "NOT_HANDSHAKED", "send HELLO first");
        }
        if (session.device_id() != event.device_id || session.boot_id() != event.boot_id) {
            return reply_error(session, event.seq, "DEVICE_MISMATCH",
                               "device id or boot id does not match session");
        }

        logger_.info("EVT " + event.device_id + " type=" + event.event_type +
                     " key=" + std::to_string(event.key));

        Ack ack;
        ack.seq = event.seq;
        ack.mode = session.mode();
        ack.interval = session.interval();
        ack.server_time = unix_now_sec();
        return send_frame(session, encode_ack(ack));
    }

    return reply_error(session, 0, "UNKNOWN_TYPE", "unknown frame type " + frame.type);
}

bool EpollServer::send_frame(Session& session, const std::string& frame) {
    session.output().append(frame);
    return flush_output(session);
}

bool EpollServer::send_error(Session& session, std::uint32_t seq, const std::string& code,
                             const std::string& message) {
    Error error;
    error.seq = seq;
    error.code = code;
    error.message = message;
    return send_frame(session, encode_error(error));
}

bool EpollServer::reply_error(Session& session, std::uint32_t seq, const std::string& code,
                              const std::string& message) {
    const int fd = session.fd();
    session.increment_error_count();
    if (!send_error(session, seq, code, message)) {
        return false;
    }
    if (session.error_count() >= 10) {
        close_session(fd, "too many protocol errors");
        return false;
    }
    return true;
}

bool EpollServer::flush_output(Session& session) {
    const int fd = session.fd();
    while (!session.output().empty()) {
        const ssize_t n = send(fd, session.output().data(), session.output().size(), MSG_NOSIGNAL);
        if (n > 0) {
            session.consume_output(static_cast<std::size_t>(n));
            session.add_bytes_out(static_cast<std::uint64_t>(n));
            continue;
        }
        if (n == 0) {
            close_session(fd, "send returned 0");
            return false;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            break;
        }
        close_session(fd, errno_text("send"));
        return false;
    }

    const std::uint32_t events =
        EPOLLIN | EPOLLRDHUP | (session.has_output() ? EPOLLOUT : 0U);
    if (!mod_fd(fd, events)) {
        close_session(fd, "epoll_ctl(mod) failed");
        return false;
    }
    return true;
}

void EpollServer::handle_timer() {
    std::uint64_t expirations = 0;
    const ssize_t ignored = read(timer_fd_, &expirations, sizeof(expirations));
    (void)ignored;

    const std::uint64_t now = monotonic_now_ms();
    const std::uint64_t timeout_ms =
        static_cast<std::uint64_t>(config_.heartbeat_timeout_sec) * 1000U;

    std::vector<int> expired;
    expired.reserve(sessions_.size());
    for (const auto& entry : sessions_) {
        if (now - entry.second->last_active_ms() > timeout_ms) {
            expired.push_back(entry.first);
        }
    }
    for (int fd : expired) {
        close_session(fd, "heartbeat timeout");
    }
}

void EpollServer::handle_signal() {
    signalfd_siginfo info{};
    const ssize_t n = read(signal_fd_, &info, sizeof(info));
    if (n == static_cast<ssize_t>(sizeof(info))) {
        logger_.info("received signal " + std::to_string(info.ssi_signo) + ", shutting down");
    }
    running_.store(false);
}

void EpollServer::handle_wakeup() {
    std::uint64_t value = 0;
    const ssize_t ignored = read(wakeup_fd_, &value, sizeof(value));
    (void)ignored;
}

void EpollServer::close_session(int fd, const std::string& reason) {
    const auto it = sessions_.find(fd);
    if (it == sessions_.end()) {
        return;
    }

    logger_.info("closing " + it->second->peer_ip() + ":" +
                 std::to_string(it->second->peer_port()) + " (" + reason + ")");
    del_fd(fd);
    ::close(fd);
    sessions_.erase(it);
}

bool EpollServer::add_fd(int fd, std::uint32_t events) {
    epoll_event event{};
    event.events = events;
    event.data.fd = fd;
    return epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, fd, &event) == 0;
}

bool EpollServer::mod_fd(int fd, std::uint32_t events) {
    epoll_event event{};
    event.events = events;
    event.data.fd = fd;
    return epoll_ctl(epoll_fd_, EPOLL_CTL_MOD, fd, &event) == 0;
}

void EpollServer::del_fd(int fd) {
    epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, fd, nullptr);
}

std::int64_t EpollServer::unix_now_sec() const {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::seconds>(now).count();
}

std::uint64_t EpollServer::monotonic_now_ms() const {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

}  // namespace watch
