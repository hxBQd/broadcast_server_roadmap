#include "Core.hpp"

std::mutex Logger::log_mutex;
std::ofstream Logger::log_file;

void Logger::Init(const std::string& filename) {
    log_file.open(filename, std::ios::app);
}

void Logger::Log(const std::string& level, SOCKET sock, const std::string& message) {
    std::lock_guard<std::mutex> lock(log_mutex);

    auto now = std::chrono::system_clock::now();
    std::time_t now_time = std::chrono::system_clock::to_time_t(now);
    struct tm timeinfo;
    localtime_s(&timeinfo, &now_time);

    char time_buf[100];
    std::strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &timeinfo);

    std::stringstream ss;
    ss << "[" << time_buf << "] [" << level << "]";
    if (sock != INVALID_SOCKET) {
        ss << " [Socket " << sock << "]";
    }
    ss << " " << message;

    std::cout << ss.str() << "\n";
    if (log_file.is_open()) {
        log_file << ss.str() << "\n";
        log_file.flush();
    }
}

// Отправка с символом \n на конце
bool sendMsg(SOCKET sock, const std::string& msg) {
    std::string packet = msg + "\n";
    int total = 0;
    int length = packet.length();
    while (total < length) {
        int sent = send(sock, packet.c_str() + total, length - total, 0);
        if (sent <= 0) return false;
        total += sent;
    }
    return true;
}

// Чтение до символа \n (решает проблему кусков > 4096 байт)
bool recvMsg(SOCKET sock, std::string& out_msg) {
    out_msg.clear();
    char c;
    while (true) {
        int result = recv(sock, &c, 1, 0);
        if (result <= 0) return false;
        if (c == '\n') break;
        if (c != '\r') out_msg += c;
    }
    return true;
}

