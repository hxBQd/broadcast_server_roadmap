#include "ServerService.hpp"
#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <cstring>

ServerService::ServerService() : server_socket(-1), is_running(false) {}

ServerService::~ServerService() {
    stop();
}

bool ServerService::start(int port) {
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket == -1) {
        std::cerr << "Error: Could not create socket\n";
        return false;
    }

    int opt = 1;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        std::cerr << "Error: Bind failed\n";
        close(server_socket);
        return false;
    }

    if (listen(server_socket, 10) < 0) {
        std::cerr << "Error: Listen failed\n";
        close(server_socket);
        return false;
    }

    is_running = true;
    acceptor_thread = std::thread(&ServerService::acceptClients, this);

    return true;
}

void ServerService::stop() {
    is_running = false;
    if (server_socket != -1) {
        close(server_socket);
        server_socket = -1;
    }

    // Закрываем все клиентские соединения
    std::lock_guard<std::mutex> lock(clients_mutex);
    for (auto& client : clients) {
        close(client.socket);
    }
    clients.clear();

    if (acceptor_thread.joinable()) {
        acceptor_thread.join();
    }
}

void ServerService::acceptClients() {
    while (is_running) {
        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);
        int client_socket = accept(server_socket, (struct sockaddr*)&client_addr, &client_len);

        if (client_socket < 0) {
            if (is_running) std::cerr << "Error: Accept failed\n";
            continue;
        }

        // Запускаем поток для нового клиента
        std::thread(&ServerService::handleClient, this, client_socket).detach();
    }
}

void ServerService::handleClient(int client_socket) {
    char buffer[4096];

    // TODO: Здесь позже добавим логику handshake (получение никнейма)
    ClientInfo new_client;
    new_client.socket = client_socket;
    new_client.nickname = "Unknown";

    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        clients.push_back(new_client);
    }

    while (is_running) {
        memset(buffer, 0, sizeof(buffer));
        int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);

        if (bytes_received <= 0) {
            disconnectClient(client_socket);
            break;
        }

        std::string message(buffer);
        // Рассылаем всем, кроме отправителя
        broadcastMessage(new_client.nickname, message, client_socket);
    }
}

void ServerService::broadcastMessage(const std::string& sender, const std::string& text, int exclude_socket) {
    std::string formatted_msg = "[" + sender + "]: " + text;

    std::lock_guard<std::mutex> lock(clients_mutex);
    for (const auto& client : clients) {
        if (client.socket != exclude_socket) {
            send(client.socket, formatted_msg.c_str(), formatted_msg.length(), 0);
        }
    }
}

void ServerService::disconnectClient(int client_socket) {
    std::lock_guard<std::mutex> lock(clients_mutex);
    for (auto it = clients.begin(); it != clients.end(); ++it) {
        if (it->socket == client_socket) {
            close(client_socket);
            clients.erase(it);
            break;
        }
    }
}

