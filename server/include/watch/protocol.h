#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>

namespace watch {

constexpr std::size_t kMaxFrameSize = 512;
constexpr int kProtocolVersion = 1;

enum class Mode {
    Normal = 0,
    Care = 1,
    Boost = 2,
};

std::string to_string(Mode mode);
std::optional<Mode> mode_from_string(std::string_view text);

struct Frame {
    std::string type;
    std::unordered_map<std::string, std::string> fields;
    std::string raw;
};

struct ParseError {
    std::string code;
    std::string message;
};

template <typename T>
using Result = std::variant<T, ParseError>;

struct Hello {
    int version = kProtocolVersion;
    std::string device_id;
    std::string firmware;
    std::string boot_id;
};

struct Welcome {
    std::string device_id;
    Mode mode = Mode::Normal;
    int interval = 10;
    std::int64_t server_time = 0;
};

struct Report {
    int version = kProtocolVersion;
    std::string device_id;
    std::string boot_id;
    std::uint32_t seq = 0;
    std::int64_t timestamp = 0;
    int battery = 0;
    int temp_x10 = 0;
    int humi_x10 = 0;
    int heart_rate = 0;
    std::uint32_t steps = 0;
    int activity = 0;
    int rssi = 0;
    std::uint8_t flags = 0;
    std::int64_t cmd_id = 0;
};

struct Heartbeat {
    std::string device_id;
    std::string boot_id;
    std::uint32_t seq = 0;
    std::int64_t cmd_id = 0;
};

struct Event {
    std::string device_id;
    std::string boot_id;
    std::uint32_t seq = 0;
    std::string event_type;
    int key = 0;
};

struct Ack {
    std::uint32_t seq = 0;
    Mode mode = Mode::Normal;
    int interval = 10;
    std::int64_t server_time = 0;
};

struct Command {
    std::int64_t id = 0;
    Mode mode = Mode::Normal;
    int interval = 10;
    std::string reason;
};

struct Error {
    std::uint32_t seq = 0;
    std::string code;
    std::string message;
};

Result<Frame> parse_frame(std::string_view line);

Result<Hello> parse_hello(std::string_view line);
Result<Report> parse_report(std::string_view line);
Result<Heartbeat> parse_heartbeat(std::string_view line);
Result<Event> parse_event(std::string_view line);
Result<Welcome> parse_welcome(std::string_view line);
Result<Ack> parse_ack(std::string_view line);
Result<Command> parse_command(std::string_view line);
Result<Error> parse_error(std::string_view line);

std::string encode_hello(const Hello& hello);
std::string encode_report(const Report& report);
std::string encode_heartbeat(const Heartbeat& heartbeat);
std::string encode_event(const Event& event);
std::string encode_welcome(const Welcome& welcome);
std::string encode_ack(const Ack& ack);
std::string encode_command(const Command& command);
std::string encode_error(const Error& error);

class LineBuffer {
public:
    enum class Status {
        NeedMore,
        FrameReady,
        TooLong,
    };

    Status feed(std::string_view chunk, std::string& line_out);
    Status next(std::string& line_out);

    void clear();
    std::size_t buffered() const { return buffer_.size(); }

private:
    std::string buffer_;
    std::size_t max_size_ = kMaxFrameSize;
};

}  // namespace watch
