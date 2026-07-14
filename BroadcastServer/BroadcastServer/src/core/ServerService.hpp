#ifndef SERVERSERVICE_HPP
#define SERVERSERVICE_HPP

#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <atomic>

// Подключаем твои модели
#include "../models/ClientInfo.hpp"
#include "../models/Message.hpp"

class ServerService {
public:
    ServerService();
    ~ServerService();

    bool start(int port);
    void stop();
    void broadcastMessage(const std::string& sender, const std::string& text, int exclude_socket = -1);

private:
    void acceptClients();
    void handleClient(int client_socket);
    void disconnectClient(int client_socket);

    int server_socket;
    std::atomic<bool> is_running;

    std::vector<ClientInfo> clients;
    std::mutex clients_mutex;
    std::thread acceptor_thread;
};

#endif // SERVERSERVICE_HPP

