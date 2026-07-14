#include "Logger.hpp"
#include <iostream>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

Logger& Logger::getInstance() {
    static Logger instance;
    return instance;
}

Logger::Logger() {
    logFile.open("server.log", std::ios::app);
}

Logger::~Logger() {
    if (logFile.is_open()) {
        logFile.close();
    }
}

std::string Logger::getCurrentTime() {
    auto now = std::chrono::system_clock::now();
    auto in_time_t = std::chrono::system_clock::to_time_t(now);
    std::stringstream ss;
    struct tm timeinfo;
    localtime_s(&timeinfo, &in_time_t);
    ss << std::put_time(&timeinfo, "%Y-%m-%d %H:%M:%S");
    return ss.str();
}

void Logger::logInfo(const std::string& msg) {
    std::lock_guard<std::mutex> lock(mtx);
    std::string output = "[" + getCurrentTime() + "] [INFO] " + msg;
    std::cout << output << "\n";
    if (logFile.is_open()) logFile << output << "\n";
}

void Logger::logEvent(SOCKET sock, const std::string& status, const std::string& msg) {
    std::lock_guard<std::mutex> lock(mtx);
    std::string output = "[" + getCurrentTime() + "] [SOCK: " + std::to_string(sock) + "] [" + status + "] " + msg;
    std::cout << output << "\n";
    if (logFile.is_open()) logFile << output << "\n";
}

void Logger::logMessage(SOCKET sock, const std::string& author, const std::string& msg) {
    std::lock_guard<std::mutex> lock(mtx);
    std::string output = "[" + getCurrentTime() + "] [SOCK: " + std::to_string(sock) + "] Client [" + author + "]: " + msg;
    std::cout << output << "\n";
    if (logFile.is_open()) logFile << output << "\n";
}

