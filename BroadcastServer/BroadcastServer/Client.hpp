#pragma once
#include "Core.hpp"

class BroadcastClient {
public:
    BroadcastClient(const std::string& host, int port);
    void start();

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
