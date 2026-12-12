#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "watch/protocol.h"

namespace watch {

class StorageError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct DeviceRow {
    std::string device_id;
    std::int64_t first_seen = 0;
    std::int64_t last_seen = 0;
    std::string last_boot;
    std::uint32_t last_seq = 0;
    std::string last_mode = "NORMAL";
    std::string firmware;
    std::string last_ip;
    bool online = false;

    std::optional<int> battery;
    std::optional<int> heart_rate;
    std::optional<std::uint32_t> steps;
    std::optional<std::int64_t> last_report_ts;
};

struct ReportRow {
    std::int64_t id = 0;
    std::string device_id;
    std::string boot_id;
    std::uint32_t seq = 0;
    std::int64_t device_ts = 0;
    std::int64_t server_ts = 0;
    int battery = 0;
    int temp_x10 = 0;
    int humi_x10 = 0;
    int heart_rate = 0;
    std::uint32_t steps = 0;
    int activity = 0;
    int rssi = 0;
    int flags = 0;
    std::string mode;
};

struct CommandRecord {
    std::int64_t id = 0;
    std::string device_id;
    Mode mode = Mode::Normal;
    int interval = 10;
    std::string reason;
    std::string state = "pending";
    std::int64_t created_at = 0;
};

struct StorageStats {
    std::int64_t devices = 0;
    std::int64_t online_devices = 0;
    std::int64_t reports = 0;
    std::int64_t commands = 0;
    std::int64_t active_commands = 0;
    std::optional<std::int64_t> last_report_ts;
};

class Storage {
public:
    explicit Storage(std::string path);
    ~Storage();

    Storage(const Storage&) = delete;
    Storage& operator=(const Storage&) = delete;

    void upsert_device(const std::string& device_id, const std::string& firmware,
                       const std::string& boot_id, const std::string& ip,
                       std::int64_t now_sec);
    void mark_online(const std::string& device_id, bool online, std::int64_t now_sec);

    // Returns true when the report was inserted, false when it was a duplicate.
    bool insert_report(const Report& report, const std::string& mode,
                       std::int64_t server_ts);

    CommandRecord create_command(const std::string& device_id, Mode mode, int interval,
                                 const std::string& reason, std::int64_t now_sec);
    void mark_command_sent(std::int64_t command_id, std::int64_t now_sec);
    void mark_command_acked(const std::string& device_id, std::int64_t command_id,
                            std::int64_t now_sec);
    void cancel_active_commands(const std::string& device_id, std::int64_t now_sec);
    std::optional<CommandRecord> latest_active_command(const std::string& device_id);

    std::vector<DeviceRow> list_devices(int limit);
    std::vector<ReportRow> recent_reports(const std::string& device_id, int limit);
    StorageStats stats();
    int schema_version();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace watch
