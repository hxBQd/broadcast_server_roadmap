#pragma once
#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <ctime>

#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")

struct ClientInfo {
    SOCKET socket;
    std::string nickname;
};

// Потокобезопасный логгер
class Logger {
public:
    static void Init(const std::string& filename);
    static void Log(const std::string& level, SOCKET sock, const std::string& message);
private:
    static std::mutex log_mutex;
    static std::ofstream log_file;
};

// Сетевые обертки для решения проблемы склейки/разбиения пакетов
bool sendMsg(SOCKET sock, const std::string& msg);
bool recvMsg(SOCKET sock, std::string& out_msg);

