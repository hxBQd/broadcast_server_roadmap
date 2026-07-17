#pragma once
#include "Core.hpp"

class BroadcastServer {
public:
    BroadcastServer(int port);
    ~BroadcastServer();

    void start();
    void stop();

private:
    void handleClient(SOCKET client_socket);
    void broadcastMessage(const std::string& message, SOCKET sender_socket);
    bool isNicknameTaken(const std::string& nickname);

    int port;
    SOCKET server_socket;
    std::atomic<bool> is_running;
    std::vector<ClientInfo> clients;
    std::mutex clients_mutex;
};

