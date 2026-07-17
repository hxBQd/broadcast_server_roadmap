#include "Server.hpp"
#include <algorithm>

// <3 А вообще это что за херня? что за конструкция
// и архитектурный приём. 1 раз такое
// вижу. Поясняй зачем этот цирк с указателем 
// и как это профессионалы могли обыграть по-другому
// или может это уже хороший подход
// [SOLVED] архитектурный приём для того чтобы сделать g_server - static
// - то есть он один на файл. Это накладывает нам структурное ограничение 
// - теперь в проге нельзя создавать >1 объекта BroadcastServer
// 
// Solution для >1 объекта BroadcastServer
// <...
//#include <vector>
//#include <algorithm>
//#include <mutex>
//
//namespace {
//    // Храним не один сервер, а список всех живых серверов в программе
//    std::vector<BroadcastServer*> g_active_servers;
//    std::mutex g_servers_mutex; // Защита от гонки потоков
//
//    BOOL WINAPI ConsoleCtrlHandler(DWORD ctrlType) {
//        if (ctrlType == CTRL_C_EVENT || ctrlType == CTRL_CLOSE_EVENT) {
//            Logger::Log("INFO", INVALID_SOCKET, "Shutdown signal received. Cleaning up all servers...");
//
//            std::lock_guard<std::mutex> lock(g_servers_mutex);
//            for (auto* server : g_active_servers) {
//                if (server) {
//                    server->stop(); // Гасим каждый сервер по очереди
//                }
//            }
//            return TRUE;
//        }
//        return FALSE;
//    }
//}
//
//BroadcastServer::BroadcastServer(int port) : port(port), server_socket(INVALID_SOCKET), is_running(false) {
//    // При создании регистрируем текущий сервер в глобальном списке
//    std::lock_guard<std::mutex> lock(g_servers_mutex);
//    g_active_servers.push_back(this);
//}
//
//BroadcastServer::~BroadcastServer() {
//    stop();
//    // При уничтожении удаляем себя из глобального списка, чтобы не бахнул вызов по мусорному адресу
//    std::lock_guard<std::mutex> lock(g_servers_mutex);
//    g_active_servers.erase(
//        std::remove(g_active_servers.begin(), g_active_servers.end(), this),
//        g_active_servers.end()
//    );
//}
// ...>

namespace {
    // Указатель для обработки Ctrl+C (без выноса в хидеры)
    BroadcastServer* g_server = nullptr;
    BOOL WINAPI ConsoleCtrlHandler(DWORD ctrlType) {
        if (ctrlType == CTRL_C_EVENT || ctrlType == CTRL_CLOSE_EVENT) {
            Logger::Log("INFO", INVALID_SOCKET, "Shutdown signal received. Cleaning up resources...");
            if (g_server) {
                g_server->stop();
            }
            return TRUE;
        }
        return FALSE;
    }
}

// 3>

BroadcastServer::BroadcastServer(int port) :
    port(port),
    server_socket(INVALID_SOCKET),
    is_running(false) {

    g_server = this;  // 3
    // ...2
}

BroadcastServer::~BroadcastServer() {
    stop();
    g_server = nullptr;
}

void BroadcastServer::start() {
    // <2 Тебе не каждется что этот блок лучше вставить 
    // в ...2 Это же логично, мать твою волшебницу, 
    // но доводы в защиту почему так не надо делать я тоже приму 
    // к сведению, либо защищай, либо исправляй
    Logger::Init("server_log.txt");
    
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        Logger::Log("ERROR", INVALID_SOCKET, "WSAStartup failed.");
        return;
    }
    // 2>

    // <4 нужна ли обёрточная функция по созданию сокета или перебор?
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket == INVALID_SOCKET) {
        Logger::Log("ERROR", INVALID_SOCKET, "Socket creation failed.");
        WSACleanup();
        return;
    }
    // 4>
    
    // <2 Эту херню надо в 2 блок? почему она тут?
    SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);
    // 2>

    // <5 Нужна ли обёрточная функция по связыванию сокета?
    sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        Logger::Log("ERROR", INVALID_SOCKET, "Bind failed. Port might be in use.");
        closesocket(server_socket);
        WSACleanup();
        return;
    }
    // 5>

    if (listen(server_socket, SOMAXCONN) == SOCKET_ERROR) {
        Logger::Log("ERROR", INVALID_SOCKET, "Listen failed.");
        closesocket(server_socket);
        WSACleanup();
        return;
    }

    is_running = true;
    Logger::Log("INFO", INVALID_SOCKET, "🚀 Broadcast server is listening on port " + std::to_string(port) + "...");
    std::cout << "Press Ctrl+C to shutdown gracefully.\n";

    while (is_running) {
        // <7 Как думаешь тут нужна обёртка функцией accept ещё одной или не надо?
        sockaddr_in client_addr;
        int client_size = sizeof(client_addr);
        SOCKET client_socket = accept(server_socket, (struct sockaddr*)&client_addr, &client_size);
        // 7>

        if (!is_running) break;

        // <7
        if (client_socket == INVALID_SOCKET) {
            Logger::Log("WARN", INVALID_SOCKET, "Accept failed: " + std::to_string(WSAGetLastError()));
            continue;
        }
        // 7>

        Logger::Log("CONNECT", client_socket, "New socket connected. Waiting for handshake...");
        std::thread(&BroadcastServer::handleClient, this, client_socket).detach();
    }

    closesocket(server_socket);
    WSACleanup();
}

void BroadcastServer::stop() {
    is_running = false;
    if (server_socket != INVALID_SOCKET) {
        closesocket(server_socket);
        server_socket = INVALID_SOCKET;
    }
    // <8 Нужен обёрточный метод или нет?
    std::lock_guard<std::mutex> lock(clients_mutex);
    for (const auto& client : clients) {
        closesocket(client.socket);
    }
    clients.clear();
    // 8> 

    Logger::Log("INFO", INVALID_SOCKET, "👋 Server shut down gracefully.");
}

bool BroadcastServer::isNicknameTaken(const std::string& nickname) {
    for (const auto& c : clients) {
        if (c.nickname == nickname) return true;
    }
    return false;
}

void BroadcastServer::broadcastMessage(const std::string& message, SOCKET sender_socket) {
    std::lock_guard<std::mutex> lock(clients_mutex);
    for (const auto& client : clients) {
        if (client.socket != sender_socket) {
            sendMsg(client.socket, message);
        }
    }
}

void BroadcastServer::handleClient(SOCKET client_socket) {
    std::string nickname;

    // 1. Ждем никнейм перед добавлением в рассылку (решает проблему)
    // <9 Нужен обёрточный метод или нет?
    if (!recvMsg(client_socket, nickname) || nickname.empty()) {
        Logger::Log("DISCONNECT", client_socket, "Client disconnected before handshake.");
        closesocket(client_socket);
        return;
    }
    // 9>
  
    // 2. Проверка уникальности (решает проблему)
    // <10 Нужен обёрточный метод или нет?
    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        if (isNicknameTaken(nickname)) {
            sendMsg(client_socket, "ERROR: Nickname already taken.");
            Logger::Log("ERROR", client_socket, "Nickname collision for: " + nickname);
            closesocket(client_socket);
            return;
        }
        clients.push_back({ client_socket, nickname });
    }
    // 10>

    std::string join_msg = "📢 " + nickname + " joined the chat!";
    Logger::Log("INFO", client_socket, nickname + " joined.");
    broadcastMessage(join_msg, client_socket);

    std::string message;
    while (is_running) {
        if (!recvMsg(client_socket, message)) {
            Logger::Log("DISCONNECT", client_socket, nickname + " disconnected.");
            break;
        }

        std::string formatted_msg = "Client [" + nickname + "]: " + message;
        Logger::Log("MESSAGE", client_socket, formatted_msg);
        broadcastMessage(formatted_msg, client_socket);
    }

    // <11 Нужен обёрточный метод или нет? P.S. Это вобще что?
    // Удаление текущего клиентского сокета при остановке сервера?
    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        clients.erase(std::remove_if(clients.begin(), clients.end(),
            [client_socket](const ClientInfo& c) { return c.socket == client_socket; }),
            clients.end());
    }
    // 11>

    std::string leave_msg = "🚪 " + nickname + " left the chat.";
    broadcastMessage(leave_msg, INVALID_SOCKET);
    closesocket(client_socket);
}

