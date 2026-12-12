#include "watch/protocol.h"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

#include "watch/crc16.h"

namespace watch {
namespace {

constexpr std::size_t kMaxFieldKeySize = 24;
constexpr std::size_t kMaxFieldValueSize = 256;
constexpr std::size_t kMaxFieldCount = 32;

bool is_hex_char(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool is_device_id_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-' || c == '.';
}

bool is_type_char(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

bool valid_device_id(std::string_view text) {
    if (text.empty() || text.size() > 32) {
        return false;
    }
    return std::all_of(text.begin(), text.end(), is_device_id_char);
}

bool valid_boot_id(std::string_view text) {
    if (text.empty() || text.size() > 32) {
        return false;
    }
    return std::all_of(text.begin(), text.end(), is_hex_char);
}

std::string sanitize(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c == '|' || c == '\r' || c == '\n') {
            out.push_back('_');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string finalize(std::string payload) {
    const uint16_t crc = crc16_ccitt(payload);
    payload += "|crc=";
    payload += crc16_hex(crc);
    payload += '\n';
    return payload;
}

std::string field(std::string_view key, std::string_view value) {
    std::string out;
    out.reserve(key.size() + value.size() + 2);
    out.append(key.data(), key.size());
    out.push_back('=');
    out.append(value.data(), value.size());
    return out;
}

bool get_string(const Frame& frame, std::string_view key, std::size_t min_len,
                std::size_t max_len, std::string& out, ParseError& error) {
    const auto it = frame.fields.find(std::string(key));
    if (it == frame.fields.end()) {
        error = ParseError{"MISSING_FIELD", "missing field " + std::string(key)};
        return false;
    }
    if (it->second.size() < min_len || it->second.size() > max_len) {
        error = ParseError{"BAD_FIELD", "field " + std::string(key) + " has invalid length"};
        return false;
    }
    out = it->second;
    return true;
}

bool get_int64(const Frame& frame, std::string_view key, std::int64_t min_value,
               std::int64_t max_value, std::int64_t& out, ParseError& error) {
    const auto it = frame.fields.find(std::string(key));
    if (it == frame.fields.end()) {
        error = ParseError{"MISSING_FIELD", "missing field " + std::string(key)};
        return false;
    }
    if (it->second.empty()) {
        error = ParseError{"BAD_FIELD", "field " + std::string(key) + " is empty"};
        return false;
    }

    std::int64_t value = 0;
    const char* begin = it->second.data();
    const char* end = begin + it->second.size();
    const auto result = std::from_chars(begin, end, value, 10);
    if (result.ec != std::errc() || result.ptr != end) {
        error = ParseError{"BAD_FIELD", "field " + std::string(key) + " is not an integer"};
        return false;
    }
    if (value < min_value || value > max_value) {
        error = ParseError{"BAD_FIELD", "field " + std::string(key) + " is out of range"};
        return false;
    }
    out = value;
    return true;
}

bool get_uint32(const Frame& frame, std::string_view key, std::uint32_t& out,
                ParseError& error) {
    std::int64_t value = 0;
    if (!get_int64(frame, key, 0, std::numeric_limits<std::uint32_t>::max(), value, error)) {
        return false;
    }
    out = static_cast<std::uint32_t>(value);
    return true;
}

bool get_optional_int64(const Frame& frame, std::string_view key, std::int64_t min_value,
                        std::int64_t max_value, std::int64_t& out, ParseError& error) {
    const auto it = frame.fields.find(std::string(key));
    if (it == frame.fields.end()) {
        out = 0;
        return true;
    }
    return get_int64(frame, key, min_value, max_value, out, error);
}

bool get_mode(const Frame& frame, std::string_view key, Mode& out, ParseError& error) {
    const auto it = frame.fields.find(std::string(key));
    if (it == frame.fields.end()) {
        error = ParseError{"MISSING_FIELD", "missing field " + std::string(key)};
        return false;
    }
    const auto mode = mode_from_string(it->second);
    if (!mode.has_value()) {
        error = ParseError{"BAD_FIELD", "invalid mode"};
        return false;
    }
    out = *mode;
    return true;
}

template <typename T>
Result<T> type_error(std::string_view expected, std::string_view actual) {
    return ParseError{"BAD_TYPE", "expected " + std::string(expected) + ", got " +
                                         std::string(actual)};
}

}  // namespace

std::string to_string(Mode mode) {
    switch (mode) {
        case Mode::Normal:
            return "NORMAL";
        case Mode::Care:
            return "CARE";
        case Mode::Boost:
            return "BOOST";
    }
    return "NORMAL";
}

std::optional<Mode> mode_from_string(std::string_view text) {
    if (text == "NORMAL") {
        return Mode::Normal;
    }
    if (text == "CARE") {
        return Mode::Care;
    }
    if (text == "BOOST") {
        return Mode::Boost;
    }
    return std::nullopt;
}

Result<Frame> parse_frame(std::string_view line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
        line.remove_suffix(1);
    }
    if (line.empty()) {
        return ParseError{"EMPTY_FRAME", "empty frame"};
    }
    if (line.size() > kMaxFrameSize) {
        return ParseError{"FRAME_TOO_LONG", "frame exceeds maximum size"};
    }

    const auto crc_pos = line.rfind("|crc=");
    if (crc_pos == std::string_view::npos) {
        return ParseError{"MISSING_CRC", "missing crc field"};
    }

    const auto crc_text = line.substr(crc_pos + 5);
    uint16_t expected_crc = 0;
    if (!parse_crc16(crc_text, expected_crc)) {
        return ParseError{"BAD_CRC", "crc must be four hex digits"};
    }

    const auto payload = line.substr(0, crc_pos);
    if (crc16_ccitt(payload) != expected_crc) {
        return ParseError{"BAD_CRC", "crc mismatch"};
    }

    Frame frame;
    frame.raw = std::string(line);

    std::size_t start = 0;
    std::size_t field_count = 0;
    bool first = true;
    while (start <= payload.size()) {
        std::size_t end = payload.find('|', start);
        if (end == std::string_view::npos) {
            end = payload.size();
        }
        const auto part = payload.substr(start, end - start);

        if (first) {
            if (part.empty() || part.size() > 16 ||
                !std::all_of(part.begin(), part.end(), is_type_char)) {
                return ParseError{"BAD_FIELD", "invalid frame type"};
            }
            frame.type = std::string(part);
            first = false;
        } else {
            ++field_count;
            if (field_count > kMaxFieldCount) {
                return ParseError{"BAD_FIELD", "too many fields"};
            }
            const auto eq = part.find('=');
            if (eq == std::string_view::npos || eq == 0) {
                return ParseError{"BAD_FIELD", "field must be key=value"};
            }
            const auto key = part.substr(0, eq);
            const auto value = part.substr(eq + 1);
            if (key.size() > kMaxFieldKeySize || value.size() > kMaxFieldValueSize) {
                return ParseError{"BAD_FIELD", "field is too long"};
            }
            const auto inserted = frame.fields.emplace(std::string(key), std::string(value));
            if (!inserted.second) {
                return ParseError{"DUPLICATE_FIELD", "duplicate field " + std::string(key)};
            }
        }

        if (end == payload.size()) {
            break;
        }
        start = end + 1;
    }

    return frame;
}

Result<Hello> parse_hello(std::string_view line) {
    const auto parsed = parse_frame(line);
    if (auto* error = std::get_if<ParseError>(&parsed)) {
        return *error;
    }
    const auto& frame = std::get<Frame>(parsed);
    if (frame.type != "HELLO") {
        return type_error<Hello>("HELLO", frame.type);
    }

    Hello hello;
    ParseError error;
    std::int64_t version = 0;
    if (!get_int64(frame, "v", kProtocolVersion, kProtocolVersion, version, error)) {
        return error;
    }
    hello.version = static_cast<int>(version);
    if (!get_string(frame, "dev", 1, 32, hello.device_id, error)) {
        return error;
    }
    if (!valid_device_id(hello.device_id)) {
        return ParseError{"BAD_FIELD", "invalid device id"};
    }
    if (!get_string(frame, "fw", 1, 32, hello.firmware, error)) {
        return error;
    }
    if (!get_string(frame, "boot", 1, 32, hello.boot_id, error)) {
        return error;
    }
    if (!valid_boot_id(hello.boot_id)) {
        return ParseError{"BAD_FIELD", "invalid boot id"};
    }
    return hello;
}

Result<Report> parse_report(std::string_view line) {
    const auto parsed = parse_frame(line);
    if (auto* error = std::get_if<ParseError>(&parsed)) {
        return *error;
    }
    const auto& frame = std::get<Frame>(parsed);
    if (frame.type != "RPT") {
        return type_error<Report>("RPT", frame.type);
    }

    Report report;
    ParseError error;
    std::int64_t version = 0;
    if (!get_int64(frame, "v", kProtocolVersion, kProtocolVersion, version, error)) {
        return error;
    }
    report.version = static_cast<int>(version);
    if (!get_string(frame, "dev", 1, 32, report.device_id, error)) {
        return error;
    }
    if (!valid_device_id(report.device_id)) {
        return ParseError{"BAD_FIELD", "invalid device id"};
    }
    if (!get_string(frame, "boot", 1, 32, report.boot_id, error)) {
        return error;
    }
    if (!valid_boot_id(report.boot_id)) {
        return ParseError{"BAD_FIELD", "invalid boot id"};
    }
    if (!get_uint32(frame, "seq", report.seq, error)) {
        return error;
    }
    if (!get_int64(frame, "ts", 0, 4102444800LL, report.timestamp, error)) {
        return error;
    }
    std::int64_t value = 0;
    if (!get_int64(frame, "bat", 0, 100, value, error)) {
        return error;
    }
    report.battery = static_cast<int>(value);
    if (!get_int64(frame, "temp", -400, 1250, value, error)) {
        return error;
    }
    report.temp_x10 = static_cast<int>(value);
    if (!get_int64(frame, "humi", 0, 1000, value, error)) {
        return error;
    }
    report.humi_x10 = static_cast<int>(value);
    if (!get_int64(frame, "hr", 0, 300, value, error)) {
        return error;
    }
    report.heart_rate = static_cast<int>(value);
    if (!get_uint32(frame, "steps", report.steps, error)) {
        return error;
    }
    if (report.steps > 10000000U) {
        return ParseError{"BAD_FIELD", "steps out of range"};
    }
    if (!get_int64(frame, "act", 0, 100, value, error)) {
        return error;
    }
    report.activity = static_cast<int>(value);
    if (!get_int64(frame, "rssi", -120, 0, value, error)) {
        return error;
    }
    report.rssi = static_cast<int>(value);
    std::int64_t flags = 0;
    if (!get_int64(frame, "flags", 0, 255, flags, error)) {
        return error;
    }
    report.flags = static_cast<std::uint8_t>(flags);
    if (!get_optional_int64(frame, "cmd_id", 0, std::numeric_limits<std::int64_t>::max(),
                            report.cmd_id, error)) {
        return error;
    }
    return report;
}

Result<Heartbeat> parse_heartbeat(std::string_view line) {
    const auto parsed = parse_frame(line);
    if (auto* error = std::get_if<ParseError>(&parsed)) {
        return *error;
    }
    const auto& frame = std::get<Frame>(parsed);
    if (frame.type != "HBT") {
        return type_error<Heartbeat>("HBT", frame.type);
    }

    Heartbeat heartbeat;
    ParseError error;
    if (!get_string(frame, "dev", 1, 32, heartbeat.device_id, error)) {
        return error;
    }
    if (!valid_device_id(heartbeat.device_id)) {
        return ParseError{"BAD_FIELD", "invalid device id"};
    }
    if (!get_string(frame, "boot", 1, 32, heartbeat.boot_id, error)) {
        return error;
    }
    if (!valid_boot_id(heartbeat.boot_id)) {
        return ParseError{"BAD_FIELD", "invalid boot id"};
    }
    if (!get_uint32(frame, "seq", heartbeat.seq, error)) {
        return error;
    }
    if (!get_optional_int64(frame, "cmd_id", 0, std::numeric_limits<std::int64_t>::max(),
                            heartbeat.cmd_id, error)) {
        return error;
    }
    return heartbeat;
}

Result<Event> parse_event(std::string_view line) {
    const auto parsed = parse_frame(line);
    if (auto* error = std::get_if<ParseError>(&parsed)) {
        return *error;
    }
    const auto& frame = std::get<Frame>(parsed);
    if (frame.type != "EVT") {
        return type_error<Event>("EVT", frame.type);
    }

    Event event;
    ParseError error;
    if (!get_string(frame, "dev", 1, 32, event.device_id, error)) {
        return error;
    }
    if (!valid_device_id(event.device_id)) {
        return ParseError{"BAD_FIELD", "invalid device id"};
    }
    if (!get_string(frame, "boot", 1, 32, event.boot_id, error)) {
        return error;
    }
    if (!valid_boot_id(event.boot_id)) {
        return ParseError{"BAD_FIELD", "invalid boot id"};
    }
    if (!get_uint32(frame, "seq", event.seq, error)) {
        return error;
    }
    if (!get_string(frame, "type", 1, 32, event.event_type, error)) {
        return error;
    }
    std::int64_t key = 0;
    if (!get_int64(frame, "key", 0, 255, key, error)) {
        return error;
    }
    event.key = static_cast<int>(key);
    return event;
}

Result<Welcome> parse_welcome(std::string_view line) {
    const auto parsed = parse_frame(line);
    if (auto* error = std::get_if<ParseError>(&parsed)) {
        return *error;
    }
    const auto& frame = std::get<Frame>(parsed);
    if (frame.type != "WELCOME") {
        return type_error<Welcome>("WELCOME", frame.type);
    }

    Welcome welcome;
    ParseError error;
    if (!get_string(frame, "dev", 1, 32, welcome.device_id, error)) {
        return error;
    }
    if (!valid_device_id(welcome.device_id)) {
        return ParseError{"BAD_FIELD", "invalid device id"};
    }
    if (!get_mode(frame, "mode", welcome.mode, error)) {
        return error;
    }
    std::int64_t interval = 0;
    if (!get_int64(frame, "interval", 1, 3600, interval, error)) {
        return error;
    }
    welcome.interval = static_cast<int>(interval);
    if (!get_int64(frame, "sts", 0, 4102444800LL, welcome.server_time, error)) {
        return error;
    }
    return welcome;
}

Result<Ack> parse_ack(std::string_view line) {
    const auto parsed = parse_frame(line);
    if (auto* error = std::get_if<ParseError>(&parsed)) {
        return *error;
    }
    const auto& frame = std::get<Frame>(parsed);
    if (frame.type != "ACK") {
        return type_error<Ack>("ACK", frame.type);
    }

    Ack ack;
    ParseError error;
    if (!get_uint32(frame, "seq", ack.seq, error)) {
        return error;
    }
    if (!get_mode(frame, "mode", ack.mode, error)) {
        return error;
    }
    std::int64_t interval = 0;
    if (!get_int64(frame, "interval", 1, 3600, interval, error)) {
        return error;
    }
    ack.interval = static_cast<int>(interval);
    if (!get_int64(frame, "sts", 0, 4102444800LL, ack.server_time, error)) {
        return error;
    }
    return ack;
}

Result<Command> parse_command(std::string_view line) {
    const auto parsed = parse_frame(line);
    if (auto* error = std::get_if<ParseError>(&parsed)) {
        return *error;
    }
    const auto& frame = std::get<Frame>(parsed);
    if (frame.type != "CMD") {
        return type_error<Command>("CMD", frame.type);
    }

    Command command;
    ParseError error;
    if (!get_optional_int64(frame, "id", 0, std::numeric_limits<std::int64_t>::max(),
                            command.id, error)) {
        return error;
    }
    if (!get_mode(frame, "mode", command.mode, error)) {
        return error;
    }
    std::int64_t interval = 0;
    if (!get_int64(frame, "interval", 1, 3600, interval, error)) {
        return error;
    }
    command.interval = static_cast<int>(interval);
    if (!get_string(frame, "reason", 1, 64, command.reason, error)) {
        return error;
    }
    return command;
}

Result<Error> parse_error(std::string_view line) {
    const auto parsed = parse_frame(line);
    if (auto* error = std::get_if<ParseError>(&parsed)) {
        return *error;
    }
    const auto& frame = std::get<Frame>(parsed);
    if (frame.type != "ERR") {
        return type_error<Error>("ERR", frame.type);
    }

    Error error_frame;
    ParseError error;
    if (!get_uint32(frame, "seq", error_frame.seq, error)) {
        return error;
    }
    if (!get_string(frame, "code", 1, 32, error_frame.code, error)) {
        return error;
    }
    if (!get_string(frame, "msg", 0, 128, error_frame.message, error)) {
        return error;
    }
    return error_frame;
}

std::string encode_hello(const Hello& hello) {
    std::string payload = "HELLO";
    payload += "|" + field("v", std::to_string(hello.version));
    payload += "|" + field("dev", sanitize(hello.device_id));
    payload += "|" + field("fw", sanitize(hello.firmware));
    payload += "|" + field("boot", sanitize(hello.boot_id));
    return finalize(std::move(payload));
}

std::string encode_report(const Report& report) {
    std::string payload = "RPT";
    payload += "|" + field("v", std::to_string(report.version));
    payload += "|" + field("dev", sanitize(report.device_id));
    payload += "|" + field("boot", sanitize(report.boot_id));
    payload += "|" + field("seq", std::to_string(report.seq));
    payload += "|" + field("ts", std::to_string(report.timestamp));
    payload += "|" + field("bat", std::to_string(report.battery));
    payload += "|" + field("temp", std::to_string(report.temp_x10));
    payload += "|" + field("humi", std::to_string(report.humi_x10));
    payload += "|" + field("hr", std::to_string(report.heart_rate));
    payload += "|" + field("steps", std::to_string(report.steps));
    payload += "|" + field("act", std::to_string(report.activity));
    payload += "|" + field("rssi", std::to_string(report.rssi));
    payload += "|" + field("flags", std::to_string(report.flags));
    payload += "|" + field("cmd_id", std::to_string(report.cmd_id));
    return finalize(std::move(payload));
}

std::string encode_heartbeat(const Heartbeat& heartbeat) {
    std::string payload = "HBT";
    payload += "|" + field("dev", sanitize(heartbeat.device_id));
    payload += "|" + field("boot", sanitize(heartbeat.boot_id));
    payload += "|" + field("seq", std::to_string(heartbeat.seq));
    payload += "|" + field("cmd_id", std::to_string(heartbeat.cmd_id));
    return finalize(std::move(payload));
}

std::string encode_event(const Event& event) {
    std::string payload = "EVT";
    payload += "|" + field("dev", sanitize(event.device_id));
    payload += "|" + field("boot", sanitize(event.boot_id));
    payload += "|" + field("seq", std::to_string(event.seq));
    payload += "|" + field("type", sanitize(event.event_type));
    payload += "|" + field("key", std::to_string(event.key));
    return finalize(std::move(payload));
}

std::string encode_welcome(const Welcome& welcome) {
    std::string payload = "WELCOME";
    payload += "|" + field("dev", sanitize(welcome.device_id));
    payload += "|" + field("mode", to_string(welcome.mode));
    payload += "|" + field("interval", std::to_string(welcome.interval));
    payload += "|" + field("sts", std::to_string(welcome.server_time));
    return finalize(std::move(payload));
}

std::string encode_ack(const Ack& ack) {
    std::string payload = "ACK";
    payload += "|" + field("seq", std::to_string(ack.seq));
    payload += "|" + field("mode", to_string(ack.mode));
    payload += "|" + field("interval", std::to_string(ack.interval));
    payload += "|" + field("sts", std::to_string(ack.server_time));
    return finalize(std::move(payload));
}

std::string encode_command(const Command& command) {
    std::string payload = "CMD";
    payload += "|" + field("id", std::to_string(command.id));
    payload += "|" + field("mode", to_string(command.mode));
    payload += "|" + field("interval", std::to_string(command.interval));
    payload += "|" + field("reason", sanitize(command.reason));
    return finalize(std::move(payload));
}

std::string encode_error(const Error& error) {
    std::string payload = "ERR";
    payload += "|" + field("seq", std::to_string(error.seq));
    payload += "|" + field("code", sanitize(error.code));
    payload += "|" + field("msg", sanitize(error.message));
    return finalize(std::move(payload));
}

LineBuffer::Status LineBuffer::feed(std::string_view chunk, std::string& line_out) {
    buffer_.append(chunk.data(), chunk.size());
    return next(line_out);
}

LineBuffer::Status LineBuffer::next(std::string& line_out) {
    const auto newline = buffer_.find('\n');
    if (newline == std::string::npos) {
        if (buffer_.size() > max_size_) {
            buffer_.clear();
            return Status::TooLong;
        }
        return Status::NeedMore;
    }

    if (newline > max_size_) {
        buffer_.erase(0, newline + 1);
        return Status::TooLong;
    }

    line_out.assign(buffer_.data(), newline);
    if (!line_out.empty() && line_out.back() == '\r') {
        line_out.pop_back();
    }
    buffer_.erase(0, newline + 1);
    return Status::FrameReady;
}

void LineBuffer::clear() {
    buffer_.clear();
}

}  // namespace watch
