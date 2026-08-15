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
        // на SOCKET-хэндл клиента (сокет клиента не unique между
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


void ClientRegistry::markReady(SOCKET socket) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& client : clients_) {
        if (client.socket == socket) {
            client.ready = true;
            break;
        }
    }
}

void ClientRegistry::broadcast(const std::string& message, SOCKET excludeSocket) {
    // Баг (был): раньше mutex_ держался ВСЁ время рассылки, включая сам
    // sender_(...) — то есть блокирующий send() по сети. Один зависший/
    // медленный клиент (переполненный TCP-буфер, плохое соединение) мог
    // задержать send() на секунды — и всё это время mutex_ занят, а
    // значит tryRegister()/remove()/closeAll() из ДРУГИХ потоков (другие
    // клиенты подключаются/отключаются в это же время) вынуждены ждать
    // тот же самый лок. Один медленный клиент подвешивал весь сервер.
    //
    // Фикс: под локом только СКОПИРОВАТЬ список получателей (это быстрая
    // операция в памяти, без сети) — и сразу отпустить лок. Сама рассылка
    // (sender_, то есть потенциально блокирующий send()) выполняется уже
    // БЕЗ лока, так что она никому больше не мешает.
    std::vector<SOCKET> recipients;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        recipients.reserve(clients_.size());
        for (const auto& client : clients_) {
            // Не шлём тем, кто ещё не получил ack хэндшейка — иначе байты
            // осядут в их TCP-буфере и разом "выстрелят" мусором, как
            // только клиент запустит receiveLoop().
            if (client.socket != excludeSocket && client.ready) {
                recipients.push_back(client.socket);
            }
        }
    } // <-- лок отпущен здесь, до начала сетевого I/O

    for (SOCKET socket : recipients) {
        sender_(socket, message);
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
