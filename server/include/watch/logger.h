#pragma once

#include <fstream>
#include <mutex>
#include <string>
#include <string_view>

namespace watch {

enum class LogLevel {
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error = 3,
};

class Logger {
public:
    explicit Logger(std::string path, LogLevel level = LogLevel::Info);
    ~Logger();

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    void set_level(LogLevel level) { level_ = level; }

    void debug(std::string_view message) { log(LogLevel::Debug, message); }
    void info(std::string_view message) { log(LogLevel::Info, message); }
    void warn(std::string_view message) { log(LogLevel::Warn, message); }
    void error(std::string_view message) { log(LogLevel::Error, message); }

    void log(LogLevel level, std::string_view message);

private:
    static const char* level_name(LogLevel level);

    std::mutex mutex_;
    std::ofstream file_;
    LogLevel level_;
};

}  // namespace watch
