#include "Server.hpp"
#include "Logger.hpp"
#include "Protocol.hpp"
#include <atomic>
#include <thread>
#include <iostream>


namespace {
    std::atomic<BroadcastServer*> g_server{ nullptr };

    BOOL WINAPI ConsoleCtrlHandler(DWORD ctrlType) {
        if (ctrlType == CTRL_C_EVENT || ctrlType == CTRL_CLOSE_EVENT) {
            Logger::Log("INFO", "Shutdown signal received. Cleaning up resources...");
            if (BroadcastServer* server = g_server.load()) {
                server->stop();
            }
            return TRUE;
        }
        return FALSE;
    }
}

BroadcastServer::BroadcastServer(int port)
    : port_(port), server_socket_(INVALID_SOCKET), is_running_(false) {
    g_server.store(this);
}

BroadcastServer::~BroadcastServer() {
    stop();
    g_server.store(nullptr);
}

void BroadcastServer::start() {
    // Logger::Init — ресурс (лог-файл), специфичный для сервера,
    // поэтому остаётся здесь (в отличие от WSAStartup, который переехал
    // в WinsockGuard в main() — см. ответ ‹2›: это два разных по природе
    // вопроса, "процессная" инициализация Winsock vs "прикладной" ресурс).
    Logger::Init("server_log.txt");

    server_socket_ = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket_ == INVALID_SOCKET) {
        Logger::Log("ERROR", "Socket creation failed.");
        return;
    }

    SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);

    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(static_cast<u_short>(port_));

    if (bind(server_socket_, reinterpret_cast<sockaddr*>(&server_addr), sizeof(server_addr)) == SOCKET_ERROR) {
        Logger::Log("ERROR", "Bind failed. Port might be in use.");
        closesocket(server_socket_);
        return;
    }

    if (listen(server_socket_, SOMAXCONN) == SOCKET_ERROR) {
        Logger::Log("ERROR", "Listen failed.");
        closesocket(server_socket_);
        return;
    }

    is_running_ = true;
    Logger::Log("INFO", "\xF0\x9F\x9A\x80 Broadcast server is listening on port " + std::to_string(port_) + "...");
    std::cout << "Press Ctrl+C to shutdown gracefully.\n";

    while (is_running_) {
        sockaddr_in client_addr{};
        int client_size = sizeof(client_addr);
        SOCKET client_socket = accept(server_socket_, reinterpret_cast<sockaddr*>(&client_addr), &client_size);

        if (!is_running_) break;

        if (client_socket == INVALID_SOCKET) {
            Logger::Log("WARN", "Accept failed: " + std::to_string(WSAGetLastError()));
            continue;
        }

        Logger::Log("CONNECT", "New socket connected. Waiting for handshake...",
            static_cast<std::uintptr_t>(client_socket));
        std::thread(&BroadcastServer::handleClient, this, client_socket).detach();
    }

    closesocket(server_socket_);
}

void BroadcastServer::stop() {
    is_running_ = false;
    if (server_socket_ != INVALID_SOCKET) {
        closesocket(server_socket_);
        server_socket_ = INVALID_SOCKET;
    }

    // Ответ на ‹8›: раньше здесь руками бегали по vector<ClientInfo> —
    // теперь это ответственность ClientRegistry.
    registry_.closeAll();

    Logger::Log("INFO", "\xF0\x9F\x91\x8B Server shut down gracefully.");
}

bool BroadcastServer::performHandshake(SOCKET client_socket, std::string& out_nickname) {
    // Ответ на ‹9›: ждём ник до того, как клиент попадёт в рассылку.
    if (!protocol::recvMsg(client_socket, out_nickname) || out_nickname.empty()) {
        Logger::Log("DISCONNECT", "Client disconnected before handshake.",
            static_cast<std::uintptr_t>(client_socket));
        return false;
    }

    // Ответ на ‹10›: проверка уникальности + регистрация теперь атомарны
    // и живут в ClientRegistry, а не размазаны по Server.
    if (!registry_.tryRegister(client_socket, out_nickname)) {
        protocol::sendMsg(client_socket, "ERROR: Nickname already taken.");
        Logger::Log("ERROR", "Nickname collision for: " + out_nickname,
            static_cast<std::uintptr_t>(client_socket));
        return false;
    }

    return true;
}

void BroadcastServer::messageLoop(SOCKET client_socket, const std::string& nickname) {
    std::string message;
    while (is_running_) {
        if (!protocol::recvMsg(client_socket, message)) {
            Logger::Log("DISCONNECT", nickname + " disconnected.",
                static_cast<std::uintptr_t>(client_socket));
            break;
        }

        std::string formatted_msg = "Client [" + nickname + "]: " + message;
        Logger::Log("MESSAGE", formatted_msg, static_cast<std::uintptr_t>(client_socket));
        registry_.broadcast(formatted_msg, client_socket);
    }
}

void BroadcastServer::handleClient(SOCKET client_socket) {
    std::string nickname;

    if (!performHandshake(client_socket, nickname)) {
        closesocket(client_socket);
        return;
    }

    Logger::Log("INFO", nickname + " joined.", static_cast<std::uintptr_t>(client_socket));
    registry_.broadcast("\xF0\x9F\x93\xA2 " + nickname + " joined the chat!", client_socket);

    messageLoop(client_socket, nickname);

    // Ответ на ‹11›: это уборка за ОДНИМ конкретным отключившимся
    // клиентом (выполняется в его собственном потоке), а не то же самое,
    // что stop()/closeAll(), который рубит ВСЕХ клиентов разом при
    // остановке сервера.
    registry_.remove(client_socket);

    registry_.broadcast("\xF0\x9F\x9A\xAA " + nickname + " left the chat.", INVALID_SOCKET);
    closesocket(client_socket);
}
