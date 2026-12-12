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
#include <ctime>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace watch {
namespace {

constexpr std::size_t kMaxOutputBuffer = 64U * 1024U;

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

std::string format_time(std::int64_t timestamp) {
    if (timestamp <= 0) {
        return "-";
    }
    const std::time_t time = static_cast<std::time_t>(timestamp);
    std::tm local{};
    localtime_r(&time, &local);
    char buffer[32] = {};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local);
    return std::string(buffer);
}

std::string optional_int(const std::optional<int>& value) {
    return value.has_value() ? std::to_string(*value) : "-";
}

std::string optional_steps(const std::optional<std::uint32_t>& value) {
    return value.has_value() ? std::to_string(*value) : "-";
}

std::string format_devices(const std::vector<DeviceRow>& devices) {
    if (devices.empty()) {
        return "no devices";
    }

    std::ostringstream out;
    out << std::left << std::setw(16) << "DEVICE" << std::setw(8) << "ONLINE"
        << std::setw(21) << "LAST SEEN" << std::setw(9) << "MODE" << std::setw(6) << "BAT"
        << std::setw(6) << "HR" << std::setw(8) << "STEPS" << '\n';
    for (const auto& device : devices) {
        out << std::left << std::setw(16) << device.device_id << std::setw(8)
            << (device.online ? "yes" : "no") << std::setw(21) << format_time(device.last_seen)
            << std::setw(9) << device.last_mode << std::setw(6) << optional_int(device.battery)
            << std::setw(6) << optional_int(device.heart_rate) << std::setw(8)
            << optional_steps(device.steps) << '\n';
    }
    return out.str();
}

std::string format_reports(const std::vector<ReportRow>& reports) {
    if (reports.empty()) {
        return "no reports";
    }

    std::ostringstream out;
    out << std::left << std::setw(8) << "ID" << std::setw(21) << "SERVER TIME" << std::setw(8)
        << "SEQ" << std::setw(6) << "BAT" << std::setw(8) << "TEMP" << std::setw(8) << "HUMI"
        << std::setw(6) << "HR" << std::setw(8) << "STEPS" << std::setw(6) << "ACT"
        << std::setw(6) << "RSSI" << std::setw(9) << "MODE" << '\n';
    for (const auto& report : reports) {
        out << std::left << std::setw(8) << report.id << std::setw(21)
            << format_time(report.server_ts) << std::setw(8) << report.seq << std::setw(6)
            << report.battery << std::setw(8) << std::fixed << std::setprecision(1)
            << static_cast<double>(report.temp_x10) / 10.0 << std::setw(8)
            << static_cast<double>(report.humi_x10) / 10.0 << std::setw(6) << report.heart_rate
            << std::setw(8) << report.steps << std::setw(6) << report.activity << std::setw(6)
            << report.rssi << std::setw(9) << report.mode << '\n';
    }
    return out.str();
}

}  // namespace

EpollServer::EpollServer(ServerConfig config, Logger& logger)
    : config_(std::move(config)), logger_(logger) {}

EpollServer::~EpollServer() {
    if (running_.load()) {
        stop();
    }
    for (auto& entry : sessions_) {
        if (storage_ != nullptr && entry.second->handshaked()) {
            try {
                storage_->mark_online(entry.second->device_id(), false, unix_now_sec());
            } catch (const StorageError& error) {
                logger_.warn("failed to mark device offline: " + std::string(error.what()));
            }
        }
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

    try {
        storage_ = std::make_unique<Storage>(config_.db_path);
    } catch (const std::exception& exception) {
        error = "storage initialization failed: " + std::string(exception.what());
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
    if (!add_fd(cli_queue_.fd(), EPOLLIN)) {
        return fail(errno_text("epoll_ctl(cli eventfd)"));
    }

    started_unix_sec_ = unix_now_sec();
    running_.store(true);
    logger_.info("listening on " + config_.bind_address + ":" + std::to_string(port_));
    logger_.info("storage ready: " + config_.db_path +
                 " schema_version=" + std::to_string(storage_->schema_version()));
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
            if (fd == cli_queue_.fd()) {
                handle_cli();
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

    while (auto request = cli_queue_.pop()) {
        complete_cli(*request, false, "server is shutting down");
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
        const std::string peer_ip =
            result != nullptr ? std::string(result) : std::string("unknown");
        const std::uint16_t peer_port = ntohs(peer.sin_port);

        if (!add_fd(fd, EPOLLIN | EPOLLRDHUP)) {
            logger_.warn(errno_text("epoll_ctl(client)"));
            ::close(fd);
            continue;
        }

        auto session = std::make_unique<Session>(fd, peer_ip, peer_port, monotonic_now_ms(),
                                                 config_.policy);
        ++total_connections_;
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
    const std::int64_t now = unix_now_sec();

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

        try {
            storage_->upsert_device(hello.device_id, hello.firmware, hello.boot_id,
                                    session.peer_ip(), now);
        } catch (const StorageError& error) {
            logger_.error("HELLO storage failed for " + hello.device_id + ": " + error.what());
            return reply_error(session, 0, "STORAGE_ERROR", "failed to register device");
        }

        session.set_device_id(hello.device_id);
        session.set_boot_id(hello.boot_id);
        session.set_handshaked(true);

        std::optional<CommandRecord> pending;
        try {
            pending = storage_->latest_active_command(hello.device_id);
        } catch (const StorageError& error) {
            logger_.error("pending command query failed for " + hello.device_id + ": " +
                          error.what());
        }

        if (pending.has_value() && pending->reason == "manual") {
            session.policy().set_manual(pending->mode, now, config_.manual_mode_ttl_sec);
        }
        session.set_mode(session.policy().current_mode());
        session.set_interval(session.policy().interval_for(session.policy().current_mode()));

        Welcome welcome;
        welcome.device_id = hello.device_id;
        welcome.mode = session.policy().current_mode();
        welcome.interval = session.policy().interval_for(welcome.mode);
        welcome.server_time = now;
        if (!send_frame(session, encode_welcome(welcome))) {
            return false;
        }

        if (pending.has_value()) {
            Command command;
            command.id = pending->id;
            command.mode = pending->mode;
            command.interval = pending->interval;
            command.reason = pending->reason;
            if (!send_frame(session, encode_command(command))) {
                return false;
            }
            try {
                storage_->mark_command_sent(pending->id, now);
            } catch (const StorageError& error) {
                logger_.warn("failed to mark command sent: " + std::string(error.what()));
            }
            ++total_commands_;
            logger_.info("sent pending command id=" + std::to_string(pending->id) + " to " +
                         hello.device_id + " mode=" + to_string(pending->mode));
        }

        logger_.info("HELLO " + hello.device_id + " fw=" + hello.firmware + " boot=" +
                     hello.boot_id + " ip=" + session.peer_ip());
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

        const auto decision = session.policy().evaluate(report, now);
        session.set_mode(decision.mode);
        session.set_interval(decision.report_interval);
        session.set_last_seq(report.seq);
        session.set_last_report(report);
        ++total_reports_;

        bool inserted = false;
        try {
            inserted = storage_->insert_report(report, to_string(decision.mode), now);
        } catch (const StorageError& error) {
            logger_.error("RPT storage failed for " + report.device_id + " seq=" +
                          std::to_string(report.seq) + ": " + error.what());
            return reply_error(session, report.seq, "STORAGE_ERROR",
                               "failed to persist report");
        }

        if (report.cmd_id > 0) {
            try {
                storage_->mark_command_acked(report.device_id, report.cmd_id, now);
            } catch (const StorageError& error) {
                logger_.warn("failed to mark command acked: " + std::string(error.what()));
            }
        }

        Ack ack;
        ack.seq = report.seq;
        ack.mode = decision.mode;
        ack.interval = decision.report_interval;
        ack.server_time = now;
        if (!send_frame(session, encode_ack(ack))) {
            return false;
        }

        logger_.debug("RPT " + report.device_id + " seq=" + std::to_string(report.seq) +
                      " bat=" + std::to_string(report.battery) +
                      " hr=" + std::to_string(report.heart_rate) +
                      " mode=" + to_string(decision.mode) +
                      (inserted ? "" : " duplicate") +
                      (decision.changed ? " (changed)" : ""));

        if (decision.changed) {
            try {
                const auto command_record =
                    storage_->create_command(report.device_id, decision.mode,
                                             decision.report_interval, "policy", now);
                Command command;
                command.id = command_record.id;
                command.mode = command_record.mode;
                command.interval = command_record.interval;
                command.reason = command_record.reason;
                if (!send_frame(session, encode_command(command))) {
                    return false;
                }
                storage_->mark_command_sent(command.id, now);
                ++total_commands_;
            } catch (const StorageError& error) {
                logger_.warn("failed to persist policy command: " +
                             std::string(error.what()));
            }
        }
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

        try {
            storage_->mark_online(heartbeat.device_id, true, now);
            if (heartbeat.cmd_id > 0) {
                storage_->mark_command_acked(heartbeat.device_id, heartbeat.cmd_id, now);
            }
        } catch (const StorageError& error) {
            logger_.warn("heartbeat storage failed: " + std::string(error.what()));
        }

        Ack ack;
        ack.seq = heartbeat.seq;
        ack.mode = session.mode();
        ack.interval = session.interval();
        ack.server_time = now;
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
        ack.server_time = now;
        return send_frame(session, encode_ack(ack));
    }

    return reply_error(session, 0, "UNKNOWN_TYPE", "unknown frame type " + frame.type);
}

bool EpollServer::send_frame(Session& session, const std::string& frame) {
    if (session.output().size() + frame.size() > kMaxOutputBuffer) {
        logger_.warn("closing " + session.peer_ip() + ":" +
                     std::to_string(session.peer_port()) + " (output buffer overflow)");
        close_session(session.fd(), "output buffer overflow");
        return false;
    }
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
    ++total_errors_;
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

void EpollServer::handle_cli() {
    cli_queue_.drain();
    while (running_.load()) {
        auto request = cli_queue_.pop();
        if (request == nullptr) {
            break;
        }
        execute_cli(request);
    }
}

void EpollServer::execute_cli(const std::shared_ptr<CliRequest>& request) {
    auto finish = [&](bool success, std::string response) {
        complete_cli(*request, success, std::move(response));
    };

    std::string audit = std::string("CLI ") + cli_command_name(request->type);
    if (!request->device_id.empty()) {
        audit += " device=" + request->device_id;
    }
    logger_.info(audit);

    try {
        switch (request->type) {
            case CliCommandType::Help:
                finish(true, cli_help_text());
                return;

            case CliCommandType::List:
                finish(true, format_devices(storage_->list_devices(request->limit)));
                return;

            case CliCommandType::Show:
                finish(true, format_reports(storage_->recent_reports(request->device_id,
                                                                     request->limit)));
                return;

            case CliCommandType::Mode: {
                Session* target = nullptr;
                for (auto& entry : sessions_) {
                    if (entry.second->handshaked() &&
                        entry.second->device_id() == request->device_id) {
                        target = entry.second.get();
                        break;
                    }
                }

                const int interval = target != nullptr
                                         ? target->policy().interval_for(request->mode)
                                         : PolicyEngine(config_.policy)
                                               .interval_for(request->mode);
                const auto record = storage_->create_command(
                    request->device_id, request->mode, interval, "manual", unix_now_sec());

                if (target == nullptr) {
                    finish(true,
                           "queued manual mode " + to_string(request->mode) + " for " +
                               request->device_id + " (command id=" +
                               std::to_string(record.id) + ", interval=" +
                               std::to_string(interval) + "s); will be sent on reconnect");
                    return;
                }

                target->policy().set_manual(request->mode, unix_now_sec(),
                                            config_.manual_mode_ttl_sec);
                target->set_mode(request->mode);
                target->set_interval(interval);

                Command command;
                command.id = record.id;
                command.mode = request->mode;
                command.interval = interval;
                command.reason = "manual";
                if (!send_frame(*target, encode_command(command))) {
                    finish(false, "failed to send command to " + request->device_id);
                    return;
                }
                storage_->mark_command_sent(record.id, unix_now_sec());
                ++total_commands_;
                finish(true, "sent manual mode " + to_string(request->mode) + " to " +
                                 request->device_id + " (command id=" +
                                 std::to_string(record.id) + ", interval=" +
                                 std::to_string(interval) + "s)");
                return;
            }

            case CliCommandType::Auto: {
                Session* target = nullptr;
                for (auto& entry : sessions_) {
                    if (entry.second->handshaked() &&
                        entry.second->device_id() == request->device_id) {
                        target = entry.second.get();
                        break;
                    }
                }

                storage_->cancel_active_commands(request->device_id, unix_now_sec());
                if (target == nullptr) {
                    finish(true, "device " + request->device_id +
                                     " is offline; auto mode will apply on reconnect");
                    return;
                }

                target->policy().clear_manual();
                PolicyDecision decision;
                if (target->last_report().has_value()) {
                    decision = target->policy().evaluate(*target->last_report(), unix_now_sec());
                } else {
                    decision.mode = Mode::Normal;
                    decision.report_interval =
                        target->policy().interval_for(Mode::Normal);
                    decision.heartbeat_interval =
                        target->policy().heartbeat_interval_for(Mode::Normal);
                    decision.changed = true;
                }
                target->set_mode(decision.mode);
                target->set_interval(decision.report_interval);

                const auto record = storage_->create_command(
                    request->device_id, decision.mode, decision.report_interval, "auto",
                    unix_now_sec());
                Command command;
                command.id = record.id;
                command.mode = decision.mode;
                command.interval = decision.report_interval;
                command.reason = "auto";
                if (!send_frame(*target, encode_command(command))) {
                    finish(false, "failed to send auto command to " + request->device_id);
                    return;
                }
                storage_->mark_command_sent(record.id, unix_now_sec());
                ++total_commands_;
                finish(true, "auto mode for " + request->device_id + " -> " +
                                 to_string(decision.mode) + " (command id=" +
                                 std::to_string(record.id) + ", interval=" +
                                 std::to_string(decision.report_interval) + "s)");
                return;
            }

            case CliCommandType::Stats: {
                const auto database = storage_->stats();
                const auto uptime = unix_now_sec() - started_unix_sec_;
                std::ostringstream out;
                out << "uptime_sec=" << uptime << " sessions=" << sessions_.size()
                    << " total_connections=" << total_connections_
                    << " total_reports=" << total_reports_
                    << " total_commands=" << total_commands_
                    << " total_errors=" << total_errors_ << "\n"
                    << "db_devices=" << database.devices
                    << " db_online=" << database.online_devices
                    << " db_reports=" << database.reports
                    << " db_commands=" << database.commands
                    << " db_active_commands=" << database.active_commands;
                if (database.last_report_ts.has_value()) {
                    out << " last_report=" << format_time(*database.last_report_ts);
                }
                finish(true, out.str());
                return;
            }

            case CliCommandType::Quit:
                finish(true, "shutting down");
                stop();
                return;

            case CliCommandType::Invalid:
                finish(false, request->parse_error.empty() ? "invalid command"
                                                           : request->parse_error);
                return;
        }
    } catch (const StorageError& error) {
        logger_.error("CLI storage error: " + std::string(error.what()));
        finish(false, "storage error: " + std::string(error.what()));
    } catch (const std::exception& error) {
        logger_.error("CLI error: " + std::string(error.what()));
        finish(false, "error: " + std::string(error.what()));
    }
}

void EpollServer::close_session(int fd, const std::string& reason) {
    const auto it = sessions_.find(fd);
    if (it == sessions_.end()) {
        return;
    }

    if (storage_ != nullptr && it->second->handshaked()) {
        const std::string device_id = it->second->device_id();
        bool has_other_session = false;
        for (const auto& entry : sessions_) {
            if (entry.first != fd && entry.second->handshaked() &&
                entry.second->device_id() == device_id) {
                has_other_session = true;
                break;
            }
        }
        if (!has_other_session) {
            try {
                storage_->mark_online(device_id, false, unix_now_sec());
            } catch (const StorageError& error) {
                logger_.warn("failed to mark device offline: " + std::string(error.what()));
            }
        }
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
