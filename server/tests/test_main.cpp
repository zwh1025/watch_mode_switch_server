#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "watch/cli.h"
#include "watch/config.h"
#include "watch/crc16.h"
#include "watch/policy.h"
#include "watch/protocol.h"
#include "watch/storage.h"

namespace {

int g_failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++g_failures;
    }
}

template <typename Function>
void check_throws(Function&& function, const std::string& message) {
    bool threw = false;
    try {
        function();
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, message);
}

std::filesystem::path unique_temp_path(const std::string& suffix) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::temp_directory_path() /
           ("watch_test_" + std::to_string(::getpid()) + "_" + std::to_string(stamp) + suffix);
}

std::vector<char*> make_argv(std::vector<std::string>& arguments) {
    std::vector<char*> result;
    result.reserve(arguments.size());
    for (auto& argument : arguments) {
        result.push_back(argument.data());
    }
    return result;
}

template <typename T>
const T* ok(const watch::Result<T>& result) {
    return std::get_if<T>(&result);
}

template <typename T>
const watch::ParseError* error(const watch::Result<T>& result) {
    return std::get_if<watch::ParseError>(&result);
}

void test_crc() {
    check(watch::crc16_ccitt("123456789") == 0x29B1, "CRC16 known vector");
    check(watch::crc16_hex(0x29B1) == "29B1", "CRC16 hex formatting");
    std::uint16_t parsed = 0;
    check(watch::parse_crc16("29B1", parsed) && parsed == 0x29B1, "CRC16 parse");
    check(!watch::parse_crc16("29B", parsed), "CRC16 rejects short text");
    check(!watch::parse_crc16("29BG", parsed), "CRC16 rejects non-hex text");
}

void test_hello_roundtrip() {
    watch::Hello input;
    input.device_id = "watch001";
    input.firmware = "1.0.0";
    input.boot_id = "AB12CD34";

    const std::string line = watch::encode_hello(input);
    const auto parsed = watch::parse_hello(line);
    const auto* value = ok(parsed);
    check(value != nullptr, "HELLO roundtrip parses");
    if (value != nullptr) {
        check(value->device_id == input.device_id, "HELLO device id");
        check(value->firmware == input.firmware, "HELLO firmware");
        check(value->boot_id == input.boot_id, "HELLO boot id");
    }
}

void test_report_roundtrip() {
    watch::Report input;
    input.device_id = "watch001";
    input.boot_id = "AB12CD34";
    input.seq = 1024;
    input.timestamp = 1760000000;
    input.battery = 87;
    input.temp_x10 = 264;
    input.humi_x10 = 512;
    input.heart_rate = 76;
    input.steps = 1234;
    input.activity = 42;
    input.rssi = -58;
    input.flags = 0x02;
    input.cmd_id = 42;

    const std::string line = watch::encode_report(input);
    const auto parsed = watch::parse_report(line);
    const auto* value = ok(parsed);
    check(value != nullptr, "RPT roundtrip parses");
    if (value != nullptr) {
        check(value->seq == input.seq, "RPT seq");
        check(value->battery == input.battery, "RPT battery");
        check(value->temp_x10 == input.temp_x10, "RPT temperature");
        check(value->humi_x10 == input.humi_x10, "RPT humidity");
        check(value->heart_rate == input.heart_rate, "RPT heart rate");
        check(value->steps == input.steps, "RPT steps");
        check(value->activity == input.activity, "RPT activity");
        check(value->rssi == input.rssi, "RPT rssi");
        check(value->flags == input.flags, "RPT flags");
        check(value->cmd_id == input.cmd_id, "RPT command id");
    }
}

void test_control_roundtrip() {
    watch::Welcome welcome;
    welcome.device_id = "watch001";
    welcome.mode = watch::Mode::Care;
    welcome.interval = 60;
    welcome.server_time = 1760000001;
    const auto welcome_parsed = watch::parse_welcome(watch::encode_welcome(welcome));
    const auto* welcome_value = ok(welcome_parsed);
    check(welcome_value != nullptr && welcome_value->mode == watch::Mode::Care,
          "WELCOME roundtrip");

    watch::Ack ack;
    ack.seq = 1024;
    ack.mode = watch::Mode::Boost;
    ack.interval = 5;
    ack.server_time = 1760000002;
    const auto ack_parsed = watch::parse_ack(watch::encode_ack(ack));
    const auto* ack_value = ok(ack_parsed);
    check(ack_value != nullptr && ack_value->mode == watch::Mode::Boost, "ACK roundtrip");

    watch::Command command;
    command.id = 7;
    command.mode = watch::Mode::Normal;
    command.interval = 10;
    command.reason = "manual";
    const auto command_parsed = watch::parse_command(watch::encode_command(command));
    const auto* command_value = ok(command_parsed);
    check(command_value != nullptr && command_value->id == 7 && command_value->reason == "manual",
          "CMD roundtrip");

    watch::Heartbeat heartbeat;
    heartbeat.device_id = "watch001";
    heartbeat.boot_id = "AB12CD34";
    heartbeat.seq = 9;
    heartbeat.cmd_id = 7;
    const auto heartbeat_parsed =
        watch::parse_heartbeat(watch::encode_heartbeat(heartbeat));
    const auto* heartbeat_value = ok(heartbeat_parsed);
    check(heartbeat_value != nullptr && heartbeat_value->cmd_id == 7, "HBT roundtrip");
}

void test_bad_frames() {
    watch::Hello hello;
    hello.device_id = "watch001";
    hello.firmware = "1.0.0";
    hello.boot_id = "AB12CD34";

    std::string bad_crc = watch::encode_hello(hello);
    const auto crc_pos = bad_crc.rfind("|crc=");
    check(crc_pos != std::string::npos, "encoded frame has crc");
    if (crc_pos != std::string::npos) {
        bad_crc[crc_pos + 5] = bad_crc[crc_pos + 5] == '0' ? '1' : '0';
        const auto parsed = watch::parse_frame(bad_crc);
        const auto* parse_error = error(parsed);
        check(parse_error != nullptr && parse_error->code == "BAD_CRC", "bad CRC rejected");
    }

    const auto missing_crc = watch::parse_frame("HELLO|v=1|dev=watch001|fw=1.0.0|boot=AB12CD34");
    const auto* missing_error = error(missing_crc);
    check(missing_error != nullptr && missing_error->code == "MISSING_CRC",
          "missing CRC rejected");

    const std::string duplicate_payload =
        "RPT|v=1|dev=watch001|boot=AB12CD34|seq=1|ts=0|bat=50|temp=250|humi=500|hr=70|"
        "steps=1|act=20|rssi=-50|flags=0|bat=60";
    const std::string duplicate_line =
        duplicate_payload + "|crc=" + watch::crc16_hex(watch::crc16_ccitt(duplicate_payload)) +
        "\n";
    const auto duplicate = watch::parse_frame(duplicate_line);
    const auto* duplicate_error = error(duplicate);
    check(duplicate_error != nullptr && duplicate_error->code == "DUPLICATE_FIELD",
          "duplicate field rejected");

    watch::Report out_of_range;
    out_of_range.device_id = "watch001";
    out_of_range.boot_id = "AB12CD34";
    out_of_range.battery = 101;
    const auto range = watch::parse_report(watch::encode_report(out_of_range));
    const auto* range_error = error(range);
    check(range_error != nullptr && range_error->code == "BAD_FIELD",
          "battery range rejected");
}

void test_line_buffer() {
    watch::Hello hello;
    hello.device_id = "watch001";
    hello.firmware = "1.0.0";
    hello.boot_id = "AB12CD34";
    const std::string encoded = watch::encode_hello(hello);
    const std::string body = encoded.substr(0, encoded.size() - 1);

    watch::LineBuffer buffer;
    std::string line;
    const auto split = encoded.size() / 2;
    check(buffer.feed(std::string_view(encoded).substr(0, split), line) ==
              watch::LineBuffer::Status::NeedMore,
          "half frame needs more");
    check(buffer.feed(std::string_view(encoded).substr(split), line) ==
              watch::LineBuffer::Status::FrameReady,
          "half frame completes");
    check(line == body, "half frame content");

    watch::LineBuffer coalesced;
    const std::string two_frames = body + "\n" + body + "\n";
    check(coalesced.feed(two_frames, line) == watch::LineBuffer::Status::FrameReady,
          "coalesced first frame");
    check(line == body, "coalesced first content");
    check(coalesced.next(line) == watch::LineBuffer::Status::FrameReady,
          "coalesced second frame");
    check(line == body, "coalesced second content");
    check(coalesced.next(line) == watch::LineBuffer::Status::NeedMore,
          "coalesced no more frames");

    watch::LineBuffer too_long;
    const std::string large(watch::kMaxFrameSize + 1, 'A');
    check(too_long.feed(large, line) == watch::LineBuffer::Status::TooLong,
          "oversized frame rejected");
}

void test_policy() {
    watch::PolicyConfig config;
    config.min_dwell_sec = 0;
    watch::PolicyEngine engine(config);

    watch::Report report;
    report.device_id = "watch001";
    report.boot_id = "AB12CD34";

    report.battery = 15;
    report.activity = 10;
    report.rssi = -60;
    auto decision = engine.evaluate(report, 100);
    check(decision.mode == watch::Mode::Care, "low battery enters CARE");

    report.battery = 22;
    decision = engine.evaluate(report, 101);
    check(decision.mode == watch::Mode::Care, "CARE hysteresis holds");

    report.battery = 26;
    decision = engine.evaluate(report, 102);
    check(decision.mode == watch::Mode::Normal, "battery recovery exits CARE");

    report.battery = 90;
    report.activity = 80;
    decision = engine.evaluate(report, 103);
    check(decision.mode == watch::Mode::Boost, "high activity enters BOOST");

    report.activity = 65;
    decision = engine.evaluate(report, 104);
    check(decision.mode == watch::Mode::Boost, "BOOST activity hysteresis holds");

    report.activity = 55;
    decision = engine.evaluate(report, 105);
    check(decision.mode == watch::Mode::Normal, "activity recovery exits BOOST");

    report.activity = 20;
    report.rssi = -90;
    decision = engine.evaluate(report, 106);
    check(decision.mode == watch::Mode::Boost, "weak signal enters BOOST");

    report.rssi = -65;
    decision = engine.evaluate(report, 107);
    check(decision.mode == watch::Mode::Normal, "signal recovery exits BOOST");

    report.battery = 90;
    report.activity = 20;
    report.rssi = -55;
    engine.set_manual(watch::Mode::Care, 200, 0);
    decision = engine.evaluate(report, 1000);
    check(decision.mode == watch::Mode::Care, "manual mode without expiry");
    engine.clear_manual();
    decision = engine.evaluate(report, 1001);
    check(decision.mode == watch::Mode::Normal, "auto policy after manual clear");
}

void test_mode_string() {
    check(watch::to_string(watch::Mode::Normal) == "NORMAL", "mode string normal");
    check(watch::to_string(watch::Mode::Care) == "CARE", "mode string care");
    check(watch::to_string(watch::Mode::Boost) == "BOOST", "mode string boost");
    check(watch::mode_from_string("CARE") == watch::Mode::Care, "mode parse care");
    check(!watch::mode_from_string("UNKNOWN").has_value(), "mode parse rejects unknown");
}

void test_config() {
    const auto config_path = unique_temp_path(".ini");
    {
        std::ofstream file(config_path);
        file << "[server]\n"
             << "bind=127.0.0.1\n"
             << "port=0\n"
             << "max_sessions=12\n"
             << "heartbeat_timeout_sec=45\n"
             << "manual_mode_ttl_sec=120\n"
             << "\n[logging]\n"
             << "level=debug\n"
             << "path=/tmp/watch-test.log\n"
             << "\n[storage]\n"
             << "db_path=/tmp/watch-test.db\n"
             << "\n[policy]\n"
             << "battery_low_enter=15\n"
             << "battery_low_exit=20\n"
             << "activity_high_enter=75\n"
             << "activity_high_exit=65\n"
             << "rssi_weak_enter=-85\n"
             << "rssi_weak_exit=-75\n"
             << "min_dwell_sec=5\n"
             << "\n[intervals]\n"
             << "normal_report=12\n"
             << "care_report=60\n"
             << "boost_report=4\n"
             << "normal_heartbeat=30\n"
             << "care_heartbeat=30\n"
             << "boost_heartbeat=10\n";
    }

    const watch::ServerConfig config = watch::load_config_file(config_path.string());
    check(config.bind_address == "127.0.0.1", "config bind");
    check(config.port == 0, "config port");
    check(config.max_sessions == 12, "config max sessions");
    check(config.heartbeat_timeout_sec == 45, "config heartbeat");
    check(config.manual_mode_ttl_sec == 120, "config manual ttl");
    check(config.log_level == watch::LogLevel::Debug, "config log level");
    check(config.db_path == "/tmp/watch-test.db", "config db path");
    check(config.policy.battery_low_enter == 15, "config battery enter");
    check(config.policy.battery_low_exit == 20, "config battery exit");
    check(config.policy.normal_report_interval == 12, "config normal interval");
    check(config.policy.boost_report_interval == 4, "config boost interval");

    const auto unknown_key_path = unique_temp_path(".ini");
    {
        std::ofstream file(unknown_key_path);
        file << "[server]\nunknown=1\n";
    }
    check_throws([&] { watch::load_config_file(unknown_key_path.string()); },
                 "unknown config key rejected");

    const auto bad_threshold_path = unique_temp_path(".ini");
    {
        std::ofstream file(bad_threshold_path);
        file << "[policy]\nbattery_low_enter=30\nbattery_low_exit=20\n";
    }
    check_throws([&] { watch::load_config_file(bad_threshold_path.string()); },
                 "cross-field threshold rejected");

    const auto duplicate_key_path = unique_temp_path(".ini");
    {
        std::ofstream file(duplicate_key_path);
        file << "[server]\nport=1\nport=2\n";
    }
    check_throws([&] { watch::load_config_file(duplicate_key_path.string()); },
                 "duplicate config key rejected");

    std::vector<std::string> arguments{"watch_server", "--port", "0", "--max-sessions", "12",
                                       "--log-level", "debug", "--db", "/tmp/watch-cli.db",
                                       "--check-config"};
    auto argv = make_argv(arguments);
    const watch::ServerConfig cli_config =
        watch::parse_command_line(static_cast<int>(argv.size()), argv.data());
    check(cli_config.port == 0, "CLI port override");
    check(cli_config.max_sessions == 12, "CLI max sessions");
    check(cli_config.log_level == watch::LogLevel::Debug, "CLI log level");
    check(cli_config.db_path == "/tmp/watch-cli.db", "CLI db path");
    check(cli_config.check_config, "CLI check config flag");

    std::filesystem::remove(config_path);
    std::filesystem::remove(unknown_key_path);
    std::filesystem::remove(bad_threshold_path);
    std::filesystem::remove(duplicate_key_path);
}

void test_cli_parse() {
    auto request = watch::parse_cli_line("list 10");
    check(request->type == watch::CliCommandType::List && request->limit == 10, "CLI list");

    request = watch::parse_cli_line("show watch001 5");
    check(request->type == watch::CliCommandType::Show && request->device_id == "watch001" &&
              request->limit == 5,
          "CLI show");

    request = watch::parse_cli_line("mode watch001 CARE");
    check(request->type == watch::CliCommandType::Mode &&
              request->device_id == "watch001" && request->mode == watch::Mode::Care,
          "CLI mode");

    request = watch::parse_cli_line("mode watch001 care");
    check(request->type == watch::CliCommandType::Mode &&
              request->mode == watch::Mode::Care,
          "CLI mode case-insensitive");

    request = watch::parse_cli_line("auto watch001");
    check(request->type == watch::CliCommandType::Auto, "CLI auto");

    request = watch::parse_cli_line("stats");
    check(request->type == watch::CliCommandType::Stats, "CLI stats");

    request = watch::parse_cli_line("quit");
    check(request->type == watch::CliCommandType::Quit, "CLI quit");

    request = watch::parse_cli_line("mode watch001 INVALID");
    check(request->type == watch::CliCommandType::Invalid, "CLI invalid mode");

    request = watch::parse_cli_line("show");
    check(request->type == watch::CliCommandType::Invalid, "CLI missing show device");

    request = watch::parse_cli_line("list 0");
    check(request->type == watch::CliCommandType::Invalid, "CLI invalid limit");
}

void test_storage() {
    const auto db_path = unique_temp_path(".db");
    {
        watch::Storage storage(db_path.string());
        check(storage.schema_version() == 1, "storage schema version");

        storage.upsert_device("watch001", "1.0.0", "AB12CD34", "127.0.0.1", 1000);

        watch::Report report;
        report.device_id = "watch001";
        report.boot_id = "AB12CD34";
        report.seq = 1;
        report.timestamp = 1001;
        report.battery = 87;
        report.temp_x10 = 264;
        report.humi_x10 = 512;
        report.heart_rate = 76;
        report.steps = 1234;
        report.activity = 42;
        report.rssi = -58;
        report.flags = 0x02;
        report.cmd_id = 7;

        check(storage.insert_report(report, "NORMAL", 1002), "storage insert report");
        check(!storage.insert_report(report, "NORMAL", 1003), "storage deduplicates report");

        const auto devices = storage.list_devices(10);
        check(devices.size() == 1, "storage device count");
        if (!devices.empty()) {
            check(devices[0].device_id == "watch001", "storage device id");
            check(devices[0].online, "storage device online");
            check(devices[0].battery == 87, "storage latest battery");
            check(devices[0].steps == 1234, "storage latest steps");
        }

        const auto reports = storage.recent_reports("watch001", 10);
        check(reports.size() == 1, "storage report count");
        if (!reports.empty()) {
            check(reports[0].temp_x10 == 264, "storage report temperature");
            check(reports[0].mode == "NORMAL", "storage report mode");
        }

        const auto command =
            storage.create_command("watch001", watch::Mode::Care, 60, "manual", 1004);
        check(command.id > 0, "storage create command");

        auto pending = storage.latest_active_command("watch001");
        check(pending.has_value() && pending->mode == watch::Mode::Care,
              "storage pending command");

        storage.mark_command_sent(command.id, 1005);
        storage.mark_command_acked("watch001", command.id, 1006);
        check(!storage.latest_active_command("watch001").has_value(),
              "storage command acknowledged");

        const auto second =
            storage.create_command("watch001", watch::Mode::Boost, 5, "manual", 1007);
        const auto active = storage.latest_active_command("watch001");
        check(active.has_value() && active->id == second.id && active->mode == watch::Mode::Boost,
              "storage latest command supersedes previous");
        storage.cancel_active_commands("watch001", 1008);
        check(!storage.latest_active_command("watch001").has_value(),
              "storage cancel active commands");

        const auto stats = storage.stats();
        check(stats.devices == 1, "storage stats devices");
        check(stats.reports == 1, "storage stats reports");
        check(stats.commands == 2, "storage stats commands");
        check(stats.active_commands == 0, "storage stats active commands");

        storage.mark_online("watch001", false, 1007);
        const auto offline = storage.list_devices(10);
        check(!offline.empty() && !offline[0].online, "storage offline state");
    }

    {
        watch::Storage reopened(db_path.string());
        check(reopened.schema_version() == 1, "storage schema persists");
        const auto devices = reopened.list_devices(10);
        check(devices.size() == 1, "storage device persists after reopen");
        const auto reports = reopened.recent_reports("watch001", 10);
        check(reports.size() == 1, "storage report persists after reopen");
        check(!reopened.latest_active_command("watch001").has_value(),
              "storage acked command persists");
    }

    std::error_code error;
    std::filesystem::remove(db_path, error);
    std::filesystem::remove(db_path.string() + "-wal", error);
    std::filesystem::remove(db_path.string() + "-shm", error);
}

}  // namespace

int main() {
    test_crc();
    test_hello_roundtrip();
    test_report_roundtrip();
    test_control_roundtrip();
    test_bad_frames();
    test_line_buffer();
    test_policy();
    test_mode_string();
    test_config();
    test_cli_parse();
    test_storage();

    if (g_failures != 0) {
        std::cerr << g_failures << " test(s) failed\n";
        return 1;
    }
    std::cout << "all tests passed\n";
    return 0;
}
