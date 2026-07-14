#include "ClientService.hpp"
#include <iostream>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>

ClientService::ClientService() : client_socket(-1), is_connected(false) {}

ClientService::~ClientService() {
    disconnect();
}

bool ClientService::connectToServer(const std::string& ip, int port, const std::string& nickname) {
    client_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (client_socket == -1) {
        std::cerr << "Error: Could not create socket\n";
        return false;
    }

    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);

    if (inet_pton(AF_INET, ip.c_str(), &server_addr.sin_addr) <= 0) {
        std::cerr << "Error: Invalid IP address\n";
        close(client_socket);
        return false;
    }

    if (connect(client_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        std::cerr << "Error: Connection failed\n";
        close(client_socket);
        return false;
    }

    is_connected = true;
    current_nickname = nickname;

    // TODO: Отправка никнейма на сервер при подключении
    // send(client_socket, nickname.c_str(), nickname.length(), 0);

    receiver_thread = std::thread(&ClientService::receiveMessages, this);

    return true;
}

void ClientService::disconnect() {
    is_connected = false;
    if (client_socket != -1) {
        close(client_socket);
        client_socket = -1;
    }
    if (receiver_thread.joinable()) {
        receiver_thread.join();
    }
}

bool ClientService::sendMessage(const std::string& text) {
    if (!is_connected || client_socket == -1) return false;

    int bytes_sent = send(client_socket, text.c_str(), text.length(), 0);
    return bytes_sent >= 0;
}

void ClientService::receiveMessages() {
    char buffer[4096];

    while (is_connected) {
        memset(buffer, 0, sizeof(buffer));
        int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);

        if (bytes_received <= 0) {
            // Сервер упал или разорвал соединение
            is_connected = false;
            // TODO: Вызвать логику реконнекта (пункт 5 из TODO.txt)
            break;
        }

        // TODO: Передать сообщение в ConsoleUI для красивого вывода поверх ввода
        std::string message(buffer);
        std::cout << "\n" << message << "\n> " << std::flush;
    }
}

