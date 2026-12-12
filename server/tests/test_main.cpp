#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>
#include <variant>

#include "watch/crc16.h"
#include "watch/policy.h"
#include "watch/protocol.h"

namespace {

int g_failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++g_failures;
    }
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
    command.mode = watch::Mode::Normal;
    command.interval = 10;
    command.reason = "manual";
    const auto command_parsed = watch::parse_command(watch::encode_command(command));
    const auto* command_value = ok(command_parsed);
    check(command_value != nullptr && command_value->reason == "manual", "CMD roundtrip");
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
}

void test_mode_string() {
    check(watch::to_string(watch::Mode::Normal) == "NORMAL", "mode string normal");
    check(watch::to_string(watch::Mode::Care) == "CARE", "mode string care");
    check(watch::to_string(watch::Mode::Boost) == "BOOST", "mode string boost");
    check(watch::mode_from_string("CARE") == watch::Mode::Care, "mode parse care");
    check(!watch::mode_from_string("UNKNOWN").has_value(), "mode parse rejects unknown");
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

    if (g_failures != 0) {
        std::cerr << g_failures << " test(s) failed\n";
        return 1;
    }
    std::cout << "all tests passed\n";
    return 0;
}
