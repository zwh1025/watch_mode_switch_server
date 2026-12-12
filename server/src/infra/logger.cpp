#include "watch/logger.h"

#include <chrono>
#include <ctime>
#include <iostream>
#include <string>
#include <utility>

namespace watch {
namespace {

std::string timestamp_now() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    localtime_r(&time, &local);

    char buffer[32] = {};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local);
    return std::string(buffer);
}

}  // namespace

Logger::Logger(std::string path, LogLevel level) : level_(level) {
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

const char* Logger::level_name(LogLevel level) {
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

void Logger::log(LogLevel level, std::string_view message) {
    if (static_cast<int>(level) < static_cast<int>(level_)) {
        return;
    }

    const std::string line = "[" + timestamp_now() + "][" + level_name(level) + "] " +
                             std::string(message);
    std::lock_guard<std::mutex> lock(mutex_);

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
