#include "watch/storage.h"

#include <sqlite3.h>

#include <filesystem>
#include <limits>
#include <string>
#include <utility>

namespace watch {
namespace {

constexpr int kSchemaVersion = 1;

[[noreturn]] void throw_sqlite(sqlite3* db, const std::string& context) {
    throw StorageError(context + ": " + sqlite3_errmsg(db));
}

void exec_sql(sqlite3* db, const char* sql, const std::string& context) {
    char* error = nullptr;
    const int rc = sqlite3_exec(db, sql, nullptr, nullptr, &error);
    if (rc != SQLITE_OK) {
        const std::string message = error != nullptr ? error : sqlite3_errmsg(db);
        sqlite3_free(error);
        throw StorageError(context + ": " + message);
    }
}

class Statement {
public:
    Statement(sqlite3* db, const char* sql) : db_(db) {
        const int rc = sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr);
        if (rc != SQLITE_OK) {
            throw_sqlite(db, "prepare failed");
        }
    }

    ~Statement() {
        if (stmt_ != nullptr) {
            sqlite3_finalize(stmt_);
        }
    }

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    sqlite3_stmt* get() { return stmt_; }

    void bind_text(int index, const std::string& value) {
        if (sqlite3_bind_text(stmt_, index, value.c_str(), -1, SQLITE_TRANSIENT) != SQLITE_OK) {
            throw_sqlite(db_, "bind_text failed");
        }
    }

    void bind_int64(int index, std::int64_t value) {
        if (sqlite3_bind_int64(stmt_, index, value) != SQLITE_OK) {
            throw_sqlite(db_, "bind_int64 failed");
        }
    }

    void bind_int(int index, int value) {
        if (sqlite3_bind_int(stmt_, index, value) != SQLITE_OK) {
            throw_sqlite(db_, "bind_int failed");
        }
    }

    bool step_row() {
        const int rc = sqlite3_step(stmt_);
        if (rc == SQLITE_ROW) {
            return true;
        }
        if (rc == SQLITE_DONE) {
            return false;
        }
        throw_sqlite(db_, "step failed");
    }

    void step_done() {
        if (step_row()) {
            throw StorageError("unexpected row from non-query statement");
        }
    }

    int column_int(int index) const { return sqlite3_column_int(stmt_, index); }

    std::int64_t column_int64(int index) const {
        return sqlite3_column_int64(stmt_, index);
    }

    bool column_is_null(int index) const {
        return sqlite3_column_type(stmt_, index) == SQLITE_NULL;
    }

    std::string column_text(int index) const {
        const unsigned char* text = sqlite3_column_text(stmt_, index);
        return text != nullptr ? std::string(reinterpret_cast<const char*>(text)) : std::string();
    }

private:
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
};

class Transaction {
public:
    explicit Transaction(sqlite3* db) : db_(db) {
        exec_sql(db_, "BEGIN IMMEDIATE;", "begin transaction");
    }

    ~Transaction() {
        if (active_) {
            sqlite3_exec(db_, "ROLLBACK;", nullptr, nullptr, nullptr);
        }
    }

    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;

    void commit() {
        exec_sql(db_, "COMMIT;", "commit transaction");
        active_ = false;
    }

private:
    sqlite3* db_;
    bool active_ = true;
};

sqlite3* open_database(const std::string& path) {
    const std::filesystem::path db_path(path);
    if (db_path.has_parent_path()) {
        std::error_code error;
        std::filesystem::create_directories(db_path.parent_path(), error);
        if (error) {
            throw StorageError("cannot create database directory: " + error.message());
        }
    }

    sqlite3* db = nullptr;
    const int rc = sqlite3_open_v2(
        path.c_str(), &db,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr);
    if (rc != SQLITE_OK) {
        const std::string message = db != nullptr ? sqlite3_errmsg(db) : "unknown error";
        if (db != nullptr) {
            sqlite3_close(db);
        }
        throw StorageError("cannot open database " + path + ": " + message);
    }

    sqlite3_busy_timeout(db, 5000);
    try {
        exec_sql(db, "PRAGMA foreign_keys = ON;", "enable foreign keys");
        exec_sql(db, "PRAGMA journal_mode = WAL;", "enable WAL");
        exec_sql(db, "PRAGMA synchronous = NORMAL;", "set synchronous mode");
    } catch (...) {
        sqlite3_close(db);
        throw;
    }
    return db;
}

void create_schema(sqlite3* db) {
    static constexpr const char* kSchema = R"SQL(
CREATE TABLE IF NOT EXISTS devices (
    device_id  TEXT PRIMARY KEY,
    first_seen INTEGER NOT NULL,
    last_seen  INTEGER NOT NULL,
    last_boot  TEXT,
    last_seq   INTEGER NOT NULL DEFAULT 0,
    last_mode  TEXT NOT NULL DEFAULT 'NORMAL',
    firmware   TEXT,
    last_ip    TEXT,
    online     INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS reports (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    device_id  TEXT NOT NULL,
    boot_id    TEXT NOT NULL,
    seq        INTEGER NOT NULL,
    device_ts  INTEGER NOT NULL,
    server_ts  INTEGER NOT NULL,
    battery    INTEGER NOT NULL,
    temp_x10   INTEGER NOT NULL,
    humi_x10   INTEGER NOT NULL,
    heart_rate INTEGER NOT NULL,
    steps      INTEGER NOT NULL,
    activity   INTEGER NOT NULL,
    rssi       INTEGER NOT NULL,
    flags      INTEGER NOT NULL,
    mode       TEXT NOT NULL,
    crc_ok     INTEGER NOT NULL DEFAULT 1,
    FOREIGN KEY (device_id) REFERENCES devices(device_id) ON DELETE CASCADE
);

CREATE UNIQUE INDEX IF NOT EXISTS ux_reports_device_boot_seq
    ON reports(device_id, boot_id, seq);
CREATE INDEX IF NOT EXISTS ix_reports_device_server_ts
    ON reports(device_id, server_ts DESC);

CREATE TABLE IF NOT EXISTS commands (
    id         INTEGER PRIMARY KEY AUTOINCREMENT,
    device_id  TEXT NOT NULL,
    mode       TEXT NOT NULL,
    interval   INTEGER NOT NULL,
    reason     TEXT NOT NULL,
    state      TEXT NOT NULL DEFAULT 'pending',
    created_at INTEGER NOT NULL,
    sent_at    INTEGER,
    acked_at   INTEGER,
    FOREIGN KEY (device_id) REFERENCES devices(device_id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS ix_commands_active
    ON commands(device_id, state, id DESC);
)SQL";

    exec_sql(db, "BEGIN IMMEDIATE;", "begin schema migration");
    try {
        exec_sql(db, kSchema, "create schema");
        exec_sql(db, "PRAGMA user_version = 1;", "set schema version");
        exec_sql(db, "COMMIT;", "commit schema migration");
    } catch (...) {
        sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
        throw;
    }
}

void migrate(sqlite3* db) {
    Statement statement(db, "PRAGMA user_version;");
    if (!statement.step_row()) {
        throw StorageError("cannot read database schema version");
    }
    const int version = statement.column_int(0);
    if (version > kSchemaVersion) {
        throw StorageError("database schema version " + std::to_string(version) +
                           " is newer than supported version " +
                           std::to_string(kSchemaVersion));
    }
    if (version < kSchemaVersion) {
        create_schema(db);
    }
}

Mode mode_from_db(const std::string& text) {
    const auto mode = mode_from_string(text);
    return mode.has_value() ? *mode : Mode::Normal;
}

}  // namespace

struct Storage::Impl {
    sqlite3* db = nullptr;

    explicit Impl(const std::string& path) : db(open_database(path)) {
        try {
            migrate(db);
            exec_sql(db, "UPDATE devices SET online = 0;", "reset online state");
        } catch (...) {
            sqlite3_close(db);
            db = nullptr;
            throw;
        }
    }

    ~Impl() {
        if (db != nullptr) {
            sqlite3_close_v2(db);
        }
    }
};

Storage::Storage(std::string path) : impl_(std::make_unique<Impl>(path)) {}

Storage::~Storage() = default;

void Storage::upsert_device(const std::string& device_id, const std::string& firmware,
                            const std::string& boot_id, const std::string& ip,
                            std::int64_t now_sec) {
    static constexpr const char* kSql = R"SQL(
INSERT INTO devices(device_id, first_seen, last_seen, last_boot, firmware, last_ip, online)
VALUES(?, ?, ?, ?, ?, ?, 1)
ON CONFLICT(device_id) DO UPDATE SET
    last_seen = excluded.last_seen,
    last_boot = excluded.last_boot,
    firmware = excluded.firmware,
    last_ip = excluded.last_ip,
    online = 1;
)SQL";
    Statement statement(impl_->db, kSql);
    statement.bind_text(1, device_id);
    statement.bind_int64(2, now_sec);
    statement.bind_int64(3, now_sec);
    statement.bind_text(4, boot_id);
    statement.bind_text(5, firmware);
    statement.bind_text(6, ip);
    statement.step_done();
}

void Storage::mark_online(const std::string& device_id, bool online, std::int64_t now_sec) {
    static constexpr const char* kSql =
        "UPDATE devices SET online = ?, last_seen = ? WHERE device_id = ?;";
    Statement statement(impl_->db, kSql);
    statement.bind_int(1, online ? 1 : 0);
    statement.bind_int64(2, now_sec);
    statement.bind_text(3, device_id);
    statement.step_done();
}

bool Storage::insert_report(const Report& report, const std::string& mode,
                            std::int64_t server_ts) {
    static constexpr const char* kInsert = R"SQL(
INSERT OR IGNORE INTO reports(
    device_id, boot_id, seq, device_ts, server_ts, battery, temp_x10, humi_x10,
    heart_rate, steps, activity, rssi, flags, mode, crc_ok)
VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 1);
)SQL";
    static constexpr const char* kUpdate =
        "UPDATE devices SET last_seq = ?, last_mode = ?, last_seen = ?, online = 1 "
        "WHERE device_id = ?;";

    Transaction transaction(impl_->db);

    Statement insert(impl_->db, kInsert);
    insert.bind_text(1, report.device_id);
    insert.bind_text(2, report.boot_id);
    insert.bind_int64(3, static_cast<std::int64_t>(report.seq));
    insert.bind_int64(4, report.timestamp);
    insert.bind_int64(5, server_ts);
    insert.bind_int(6, report.battery);
    insert.bind_int(7, report.temp_x10);
    insert.bind_int(8, report.humi_x10);
    insert.bind_int(9, report.heart_rate);
    insert.bind_int64(10, static_cast<std::int64_t>(report.steps));
    insert.bind_int(11, report.activity);
    insert.bind_int(12, report.rssi);
    insert.bind_int(13, static_cast<int>(report.flags));
    insert.bind_text(14, mode);
    insert.step_done();

    const bool inserted = sqlite3_changes(impl_->db) > 0;

    Statement update(impl_->db, kUpdate);
    update.bind_int64(1, static_cast<std::int64_t>(report.seq));
    update.bind_text(2, mode);
    update.bind_int64(3, server_ts);
    update.bind_text(4, report.device_id);
    update.step_done();

    transaction.commit();
    return inserted;
}

CommandRecord Storage::create_command(const std::string& device_id, Mode mode, int interval,
                                      const std::string& reason, std::int64_t now_sec) {
    static constexpr const char* kEnsureDevice = R"SQL(
INSERT OR IGNORE INTO devices(device_id, first_seen, last_seen, online)
VALUES(?, ?, ?, 0);
)SQL";
    static constexpr const char* kCancel = R"SQL(
UPDATE commands SET state = 'canceled', acked_at = ?
WHERE device_id = ? AND state IN ('pending', 'sent');
)SQL";
    static constexpr const char* kInsert = R"SQL(
INSERT INTO commands(device_id, mode, interval, reason, state, created_at)
VALUES(?, ?, ?, ?, 'pending', ?);
)SQL";

    Transaction transaction(impl_->db);

    Statement ensure(impl_->db, kEnsureDevice);
    ensure.bind_text(1, device_id);
    ensure.bind_int64(2, now_sec);
    ensure.bind_int64(3, now_sec);
    ensure.step_done();

    Statement cancel(impl_->db, kCancel);
    cancel.bind_int64(1, now_sec);
    cancel.bind_text(2, device_id);
    cancel.step_done();

    Statement insert(impl_->db, kInsert);
    insert.bind_text(1, device_id);
    insert.bind_text(2, to_string(mode));
    insert.bind_int(3, interval);
    insert.bind_text(4, reason);
    insert.bind_int64(5, now_sec);
    insert.step_done();

    const std::int64_t id = sqlite3_last_insert_rowid(impl_->db);
    transaction.commit();

    CommandRecord record;
    record.id = id;
    record.device_id = device_id;
    record.mode = mode;
    record.interval = interval;
    record.reason = reason;
    record.state = "pending";
    record.created_at = now_sec;
    return record;
}

void Storage::mark_command_sent(std::int64_t command_id, std::int64_t now_sec) {
    static constexpr const char* kSql =
        "UPDATE commands SET state = 'sent', sent_at = ? "
        "WHERE id = ? AND state IN ('pending', 'sent');";
    Statement statement(impl_->db, kSql);
    statement.bind_int64(1, now_sec);
    statement.bind_int64(2, command_id);
    statement.step_done();
}

void Storage::mark_command_acked(const std::string& device_id, std::int64_t command_id,
                                 std::int64_t now_sec) {
    static constexpr const char* kSql =
        "UPDATE commands SET state = 'acked', acked_at = ? "
        "WHERE id = ? AND device_id = ? AND state IN ('pending', 'sent');";
    Statement statement(impl_->db, kSql);
    statement.bind_int64(1, now_sec);
    statement.bind_int64(2, command_id);
    statement.bind_text(3, device_id);
    statement.step_done();
}

void Storage::cancel_active_commands(const std::string& device_id, std::int64_t now_sec) {
    static constexpr const char* kSql =
        "UPDATE commands SET state = 'canceled', acked_at = ? "
        "WHERE device_id = ? AND state IN ('pending', 'sent');";
    Statement statement(impl_->db, kSql);
    statement.bind_int64(1, now_sec);
    statement.bind_text(2, device_id);
    statement.step_done();
}

std::optional<CommandRecord> Storage::latest_active_command(const std::string& device_id) {
    static constexpr const char* kSql = R"SQL(
SELECT id, device_id, mode, interval, reason, state, created_at
FROM commands
WHERE device_id = ? AND state IN ('pending', 'sent')
ORDER BY id DESC
LIMIT 1;
)SQL";
    Statement statement(impl_->db, kSql);
    statement.bind_text(1, device_id);
    if (!statement.step_row()) {
        return std::nullopt;
    }

    CommandRecord record;
    record.id = statement.column_int64(0);
    record.device_id = statement.column_text(1);
    record.mode = mode_from_db(statement.column_text(2));
    record.interval = statement.column_int(3);
    record.reason = statement.column_text(4);
    record.state = statement.column_text(5);
    record.created_at = statement.column_int64(6);
    return record;
}

std::vector<DeviceRow> Storage::list_devices(int limit) {
    static constexpr const char* kSql = R"SQL(
SELECT d.device_id, d.first_seen, d.last_seen, d.last_boot, d.last_seq, d.last_mode,
       d.firmware, d.last_ip, d.online,
       r.battery, r.heart_rate, r.steps, r.server_ts
FROM devices d
LEFT JOIN reports r ON r.id = (
    SELECT r2.id FROM reports r2 WHERE r2.device_id = d.device_id ORDER BY r2.id DESC LIMIT 1
)
ORDER BY d.last_seen DESC
LIMIT ?;
)SQL";
    Statement statement(impl_->db, kSql);
    statement.bind_int(1, limit);

    std::vector<DeviceRow> result;
    while (statement.step_row()) {
        DeviceRow row;
        row.device_id = statement.column_text(0);
        row.first_seen = statement.column_int64(1);
        row.last_seen = statement.column_int64(2);
        row.last_boot = statement.column_text(3);
        row.last_seq = static_cast<std::uint32_t>(statement.column_int64(4));
        row.last_mode = statement.column_text(5);
        row.firmware = statement.column_text(6);
        row.last_ip = statement.column_text(7);
        row.online = statement.column_int(8) != 0;
        if (!statement.column_is_null(9)) {
            row.battery = statement.column_int(9);
        }
        if (!statement.column_is_null(10)) {
            row.heart_rate = statement.column_int(10);
        }
        if (!statement.column_is_null(11)) {
            row.steps = static_cast<std::uint32_t>(statement.column_int64(11));
        }
        if (!statement.column_is_null(12)) {
            row.last_report_ts = statement.column_int64(12);
        }
        result.push_back(std::move(row));
    }
    return result;
}

std::vector<ReportRow> Storage::recent_reports(const std::string& device_id, int limit) {
    static constexpr const char* kSql = R"SQL(
SELECT id, device_id, boot_id, seq, device_ts, server_ts, battery, temp_x10, humi_x10,
       heart_rate, steps, activity, rssi, flags, mode
FROM reports
WHERE device_id = ?
ORDER BY id DESC
LIMIT ?;
)SQL";
    Statement statement(impl_->db, kSql);
    statement.bind_text(1, device_id);
    statement.bind_int(2, limit);

    std::vector<ReportRow> result;
    while (statement.step_row()) {
        ReportRow row;
        row.id = statement.column_int64(0);
        row.device_id = statement.column_text(1);
        row.boot_id = statement.column_text(2);
        row.seq = static_cast<std::uint32_t>(statement.column_int64(3));
        row.device_ts = statement.column_int64(4);
        row.server_ts = statement.column_int64(5);
        row.battery = statement.column_int(6);
        row.temp_x10 = statement.column_int(7);
        row.humi_x10 = statement.column_int(8);
        row.heart_rate = statement.column_int(9);
        row.steps = static_cast<std::uint32_t>(statement.column_int64(10));
        row.activity = statement.column_int(11);
        row.rssi = statement.column_int(12);
        row.flags = statement.column_int(13);
        row.mode = statement.column_text(14);
        result.push_back(std::move(row));
    }
    return result;
}

StorageStats Storage::stats() {
    StorageStats result;

    {
        Statement count(impl_->db, "SELECT COUNT(*) FROM devices;");
        if (count.step_row()) {
            result.devices = count.column_int64(0);
        }
    }
    {
        Statement count(impl_->db, "SELECT COUNT(*) FROM devices WHERE online = 1;");
        if (count.step_row()) {
            result.online_devices = count.column_int64(0);
        }
    }
    {
        Statement count(impl_->db, "SELECT COUNT(*) FROM reports;");
        if (count.step_row()) {
            result.reports = count.column_int64(0);
        }
    }
    {
        Statement count(impl_->db, "SELECT COUNT(*) FROM commands;");
        if (count.step_row()) {
            result.commands = count.column_int64(0);
        }
    }
    {
        Statement count(impl_->db,
                        "SELECT COUNT(*) FROM commands WHERE state IN ('pending', 'sent');");
        if (count.step_row()) {
            result.active_commands = count.column_int64(0);
        }
    }
    {
        Statement latest(impl_->db, "SELECT MAX(server_ts) FROM reports;");
        if (latest.step_row() && !latest.column_is_null(0)) {
            result.last_report_ts = latest.column_int64(0);
        }
    }
    return result;
}

int Storage::schema_version() {
    Statement statement(impl_->db, "PRAGMA user_version;");
    if (!statement.step_row()) {
        throw StorageError("cannot read schema version");
    }
    return statement.column_int(0);
}

}  // namespace watch
