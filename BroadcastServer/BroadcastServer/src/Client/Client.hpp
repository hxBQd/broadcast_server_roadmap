#pragma once
#include <string>
#include <atomic>
#include <mutex>
#include <winsock2.h>

class BroadcastClient {
public:
    BroadcastClient(const std::string& host, int port);
    void start();
    // Вызывается системным обработчиком консольных событий (Ctrl+C/закрытие
    // окна) — публичный метод по той же схеме, что и BroadcastServer::stop().
    void handleAbort();
    ~BroadcastClient();

private:
    void receiveLoop();
    void inputLoop();

    std::string host;
    int port;
    SOCKET client_socket;
    std::atomic<bool> is_connected;
    std::string current_input;
    std::mutex input_mutex;
    std::string nickname;
};
