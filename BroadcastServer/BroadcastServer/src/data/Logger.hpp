#pragma once
#include <string>
#include <fstream>
#include <mutex>
#include <winsock2.h>

class Logger {
public:
    static Logger& getInstance();

    // Запрещаем копирование синглтона
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    void logInfo(const std::string& msg);
    void logEvent(SOCKET sock, const std::string& status, const std::string& msg);
    void logMessage(SOCKET sock, const std::string& author, const std::string& msg);

private:
    Logger();
    ~Logger();

    std::string getCurrentTime();

    std::ofstream logFile;
    std::mutex mtx;
};
