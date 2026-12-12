#include "watch/logger.h"

#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>

namespace watch {
namespace {

std::string timestamp_now() {
    const auto now = std::chrono::system_clock::now();
    const auto millis =
        std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    localtime_r(&time, &local);

    char base[32] = {};
    std::strftime(base, sizeof(base), "%Y-%m-%d %H:%M:%S", &local);

    char result[40] = {};
    std::snprintf(result, sizeof(result), "%s.%03d", base, static_cast<int>(millis.count()));
    return std::string(result);
}

std::string lowercase(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

}  // namespace

const char* log_level_to_string(LogLevel level) {
    switch (level) {
        case LogLevel::Debug:
            return "DEBUG";
        case LogLevel::Info:
            return "INFO";
        case LogLevel::Warn:
            return "WARN";
        case LogLevel::Error:
            return "ERROR";
    }
    return "INFO";
}

std::optional<LogLevel> log_level_from_string(std::string_view text) {
    const std::string value = lowercase(text);
    if (value == "debug") {
        return LogLevel::Debug;
    }
    if (value == "info") {
        return LogLevel::Info;
    }
    if (value == "warn" || value == "warning") {
        return LogLevel::Warn;
    }
    if (value == "error") {
        return LogLevel::Error;
    }
    return std::nullopt;
}

std::mutex& console_mutex() {
    static std::mutex mutex;
    return mutex;
}

Logger::Logger(std::string path, LogLevel level) : level_(level) {
    const std::filesystem::path log_path(path);
    if (log_path.has_parent_path()) {
        std::error_code error;
        std::filesystem::create_directories(log_path.parent_path(), error);
        if (error) {
            std::cerr << "[WARN] cannot create log directory for " << path << ": "
                      << error.message() << "\n";
        }
    }

    file_.open(path, std::ios::app);
    if (!file_.is_open()) {
        std::cerr << "[WARN] cannot open log file: " << path << ", console only\n";
    }
}

Logger::~Logger() {
    if (file_.is_open()) {
        file_.flush();
        file_.close();
    }
}

void Logger::log(LogLevel level, std::string_view message) {
    if (static_cast<int>(level) < static_cast<int>(level_)) {
        return;
    }

    const std::string line = "[" + timestamp_now() + "][" + log_level_to_string(level) + "] " +
                             std::string(message);
    std::lock_guard<std::mutex> lock(mutex_);
    std::lock_guard<std::mutex> console_lock(console_mutex());

    if (level == LogLevel::Warn || level == LogLevel::Error) {
        std::cerr << line << '\n';
    } else {
        std::cout << line << '\n';
    }

    if (file_.is_open()) {
        file_ << line << '\n';
        file_.flush();
    }
}

}  // namespace watch
