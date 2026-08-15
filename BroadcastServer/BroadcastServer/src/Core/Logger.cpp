#include "Core/Logger.hpp"
#include <iostream>
#include <sstream>
#include <chrono>
#include <ctime>
#define WIN32_LEAN_AND_MEAN     // не тянуть старый winsock.h — на всякий случай,
#include <windows.h>              // GetCurrentProcessId() объявлена тут же, но
                                  // корректно, с настроенными макросами архитектуры

std::mutex Logger::log_mutex_;
std::ofstream Logger::log_file_;

void Logger::Init(const std::string& filename) {

    std::lock_guard<std::mutex> lock(log_mutex_);
    // Баг, найденный при написании тестов (LoggerTests.cpp,
    // init_called_twice_switches_to_the_new_file): std::ofstream::open()
    // на уже открытом потоке молча проваливается (взводит failbit),
    // но is_open() продолжает возвращать true — то есть Log() как ни в
    // чём не бывало продолжает писать в СТАРЫЙ файл. В проде это не
    // проявлялось, потому что Init() вызывается один раз за процесс
    // (Server и Client — разные .exe) — но ничто в публичном API не
    // запрещает вызвать Init() дважды, и раз это законный вызов, он
    // обязан реально переключить файл, а не тихо проигнорировать себя.
    if (log_file_.is_open()) {
        log_file_.close();
    }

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
    ss << "[" << time_buf << "] [PID " << GetCurrentProcessId() << "] [" << level << "]";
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

void Logger::Shutdown() {
    std::lock_guard<std::mutex> lock(log_mutex_);
    if (log_file_.is_open()) {
        log_file_.close();
    }
}