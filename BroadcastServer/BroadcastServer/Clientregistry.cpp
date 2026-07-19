#include "ClientRegistry.hpp"
#include "Protocol.hpp"
#include <algorithm>

bool ClientRegistry::tryRegister(SOCKET socket, const std::string& nickname) {
    std::lock_guard<std::mutex> lock(mutex_);

    bool taken = std::any_of(clients_.begin(), clients_.end(),
        [&nickname](const ClientInfo& c) { return c.nickname == nickname; });
    if (taken) {
        return false;
    }

    clients_.push_back({ socket, nickname });
    return true;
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
            protocol::sendMsg(client.socket, message);
        }
    }
}

void ClientRegistry::closeAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& client : clients_) {
        closesocket(client.socket);
    }
    clients_.clear();
}
