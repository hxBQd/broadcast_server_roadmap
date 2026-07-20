#pragma once
#include <atomic>
#include <string>
#include <winsock2.h>
#include "Server/ClientRegistry.hpp"

// Отвечает только за транспортный уровень: слушать порт, принимать
// соединения, гонять цикл чтения на клиента. Вся логика "кто
// подключён / кому разослать" делегирована в ClientRegistry
// (см. ответ на вопрос ‹6›).
class BroadcastServer {
public:
    explicit BroadcastServer(int port);
    ~BroadcastServer();

    void start();
    void stop();

    BroadcastServer(const BroadcastServer&) = delete;
    BroadcastServer& operator=(const BroadcastServer&) = delete;

private:
    void handleClient(SOCKET client_socket);

    // Разбивка handleClient на именованные шаги — ответ на ‹9›:
    // это не "переиспользуемые обёртки", а декомпозиция одного
    // перегруженного метода на читаемые именованные шаги.
    bool performHandshake(SOCKET client_socket, std::string& out_nickname);
    void messageLoop(SOCKET client_socket, const std::string& nickname);

    int port_;
    SOCKET server_socket_;
    std::atomic<bool> is_running_;
    std::atomic<bool> stopping_;
    ClientRegistry registry_;
};