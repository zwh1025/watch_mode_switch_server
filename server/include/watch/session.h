#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "watch/policy.h"
#include "watch/protocol.h"

namespace watch {

class Session {
public:
    Session(int fd, std::string peer_ip, std::uint16_t peer_port, std::uint64_t now_ms,
            PolicyConfig policy_config);

    int fd() const { return fd_; }
    const std::string& peer_ip() const { return peer_ip_; }
    std::uint16_t peer_port() const { return peer_port_; }

    std::uint64_t last_active_ms() const { return last_active_ms_; }
    void touch(std::uint64_t now_ms) { last_active_ms_ = now_ms; }

    LineBuffer& input() { return input_; }
    std::string& output() { return output_; }
    const std::string& output() const { return output_; }
    bool has_output() const { return !output_.empty(); }
    void consume_output(std::size_t n) { output_.erase(0, n); }

    bool handshaked() const { return handshaked_; }
    void set_handshaked(bool value) { handshaked_ = value; }

    const std::string& device_id() const { return device_id_; }
    void set_device_id(std::string value) { device_id_ = std::move(value); }

    const std::string& boot_id() const { return boot_id_; }
    void set_boot_id(std::string value) { boot_id_ = std::move(value); }

    std::uint32_t last_seq() const { return last_seq_; }
    void set_last_seq(std::uint32_t seq) { last_seq_ = seq; }

    Mode mode() const { return mode_; }
    void set_mode(Mode mode) { mode_ = mode; }

    int interval() const { return interval_; }
    void set_interval(int interval) { interval_ = interval; }

    PolicyEngine& policy() { return policy_; }
    const PolicyEngine& policy() const { return policy_; }

    void set_last_report(const Report& report) { last_report_ = report; }
    const std::optional<Report>& last_report() const { return last_report_; }

    int error_count() const { return error_count_; }
    void increment_error_count() { ++error_count_; }

    std::uint64_t bytes_in() const { return bytes_in_; }
    std::uint64_t bytes_out() const { return bytes_out_; }
    void add_bytes_in(std::uint64_t n) { bytes_in_ += n; }
    void add_bytes_out(std::uint64_t n) { bytes_out_ += n; }

private:
    int fd_;
    std::string peer_ip_;
    std::uint16_t peer_port_;
    std::uint64_t last_active_ms_;

    LineBuffer input_;
    std::string output_;

    bool handshaked_ = false;
    std::string device_id_;
    std::string boot_id_;
    std::uint32_t last_seq_ = 0;
    Mode mode_ = Mode::Normal;
    int interval_ = 10;
    PolicyEngine policy_;
    std::optional<Report> last_report_;
    int error_count_ = 0;
    std::uint64_t bytes_in_ = 0;
    std::uint64_t bytes_out_ = 0;
};

}  // namespace watch
