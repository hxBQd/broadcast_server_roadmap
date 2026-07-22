#include "Server/ClientRegistry.hpp"
#include "Network/Protocol.hpp"
#include <algorithm>

ClientRegistry::ClientRegistry()
    : sender_(protocol::sendMsg),
    closer_([](SOCKET s) { closesocket(s); }) {}

ClientRegistry::ClientRegistry(SenderFn sender, CloserFn closer)
    : sender_(std::move(sender)), closer_(std::move(closer)) {}


std::optional<std::string> ClientRegistry::tryRegister(SOCKET socket, const std::string& requestedNickname) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::string finalNickname = requestedNickname;

    if (finalNickname.empty()) {
        // Генерируем гарантированно уникальное имя сами — не полагаемся
        // на SOCKET-хэндл клиента (см. TODO 11: он не unique между
        // разными процессами-клиентами).
        do {
            finalNickname = "Anonymous" + std::to_string(++anonymousCounter_);
        } while (std::any_of(clients_.begin(), clients_.end(),
            [&finalNickname](const ClientInfo& c) { return c.nickname == finalNickname; }));
    }
    else {
        bool taken = std::any_of(clients_.begin(), clients_.end(),
            [&finalNickname](const ClientInfo& c) { return c.nickname == finalNickname; });
        if (taken) {
            return std::nullopt;
        }
    }

    clients_.push_back({ socket, finalNickname });
    return finalNickname;
}

void ClientRegistry::remove(SOCKET socket) {
    std::lock_guard<std::mutex> lock(mutex_);
    clients_.erase(
        std::remove_if(clients_.begin(), clients_.end(),
            [socket](const ClientInfo& c) { return c.socket == socket; }),
        clients_.end());
}

void ClientRegistry::broadcast(const std::string& message, SOCKET excludeSocket) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& client : clients_) {
        if (client.socket != excludeSocket) {
            //protocol::sendMsg(client.socket, message);
            sender_(client.socket, message);
        }
    }
}

void ClientRegistry::closeAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& client : clients_) {
        //closesocket(client.socket);
        closer_(client.socket);
    }
    clients_.clear();
}