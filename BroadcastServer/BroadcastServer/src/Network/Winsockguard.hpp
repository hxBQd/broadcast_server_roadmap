#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")

// RAII-обёртка над WSAStartup/WSACleanup.
// Раньше и Server::start(), и BroadcastClient::start() каждый сами
// вызывали WSAStartup/WSACleanup — дублирование, плюс это была
// "процессная" инициализация, спрятанная внутри метода конкретного
// объекта (см. ответ на вопрос ‹2›). Теперь она создаётся один раз
// в main(), до вызова start()/connect(), и живёт до конца программы.
class WinsockGuard {
public:
    WinsockGuard() {
        ok_ = (WSAStartup(MAKEWORD(2, 2), &wsaData_) == 0);
    }
    ~WinsockGuard() {
        if (ok_) {
            WSACleanup();
        }
    }

    bool isOk() const { return ok_; }

    WinsockGuard(const WinsockGuard&) = delete;
    WinsockGuard& operator=(const WinsockGuard&) = delete;

private:
    WSADATA wsaData_{};
    bool ok_ = false;
};
