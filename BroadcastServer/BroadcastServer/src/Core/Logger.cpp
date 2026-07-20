#include "Core/Logger.hpp"
#include <iostream>
#include <sstream>
#include <chrono>
#include <ctime>

std::mutex Logger::log_mutex_;
std::ofstream Logger::log_file_;

void Logger::Init(const std::string& filename) {
    log_file_.open(filename, std::ios::app);
}

void Logger::Log(const std::string& level, const std::string& message, std::uintptr_t contextId) {
    std::lock_guard<std::mutex> lock(log_mutex_);

    auto now = std::chrono::system_clock::now();
    std::time_t now_time = std::chrono::system_clock::to_time_t(now);
    struct tm timeinfo;
    localtime_s(&timeinfo, &now_time);

    char time_buf[100];
    std::strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &timeinfo);

    std::stringstream ss;
    ss << "[" << time_buf << "] [" << level << "]";
    if (contextId != kNoContext) {
        ss << " [Socket " << contextId << "]";
    }
    ss << " " << message;

    std::cout << ss.str() << "\n";
    if (log_file_.is_open()) {
        log_file_ << ss.str() << "\n";
        log_file_.flush();
    }
}