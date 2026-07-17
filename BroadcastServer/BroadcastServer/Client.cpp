#include "Client.hpp"
#include <conio.h> 

BroadcastClient::BroadcastClient(const std::string& host, int port)
    : host(host), port(port), client_socket(INVALID_SOCKET), is_connected(false) {}

void BroadcastClient::start() {
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "❌ WSAStartup failed.\n";
        return;
    }

    // Внешний цикл для авто-реконнекта (решает проблемы)
    while (true) {
        client_socket = socket(AF_INET, SOCK_STREAM, 0);
        if (client_socket == INVALID_SOCKET) {
            std::cerr << "❌ Socket creation failed.\n";
            break;
        }

        sockaddr_in server_addr;
        server_addr.sin_family = AF_INET;
        server_addr.sin_port = htons(port);
        inet_pton(AF_INET, host.c_str(), &server_addr.sin_addr);

        std::cout << "🔌 Connecting to server at " << host << ":" << port << "...\n";

        if (connect(client_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
            std::cout << "❌ Server is unavailable. Please wait until it works...\n";
            closesocket(client_socket);
            std::this_thread::sleep_for(std::chrono::seconds(3));
            continue;
        }

        std::cout << "✅ Successfully connected to the server!\n";

        if (nickname.empty()) {
            std::cout << "Enter your nickname: ";
            std::getline(std::cin, nickname);
            if (nickname.empty()) nickname = "Anonymous";
        }

        sendMsg(client_socket, nickname);

        is_connected = true;
        current_input.clear();
        std::cout << "\nWelcome to the chat, " << nickname << "!\n";
        std::cout << "Type your messages below (or type 'quit' to exit):\n";
        std::cout << "--------------------------------------------------\n> ";

        std::thread receiver(&BroadcastClient::receiveLoop, this);

        inputLoop(); // Блокируем главный поток ручным вводом

        is_connected = false;
        closesocket(client_socket);
        if (receiver.joinable()) {
            receiver.join();
        }

        if (current_input == "quit") {
            break; // Если юзер сам вышел, рубим цикл навсегда
        }

        std::cout << "🔄 Preparing to reconnect...\n";
        std::this_thread::sleep_for(std::chrono::seconds(3));
    }

    WSACleanup();
}

void BroadcastClient::receiveLoop() {
    std::string msg;
    while (is_connected) {
        if (recvMsg(client_socket, msg)) {
            // Обработка ошибки неуникального имени
            if (msg.find("ERROR: Nickname already taken") != std::string::npos) {
                std::cout << "\n❌ " << msg << "\n";
                nickname.clear(); // Сбрасываем ник, чтобы запросить снова
                is_connected = false;
                break;
            }

            // Магия стирания текущей строки и ее возврата (решает проблему)
            std::lock_guard<std::mutex> lock(input_mutex);
            std::cout << "\r                                                                                \r";
            std::cout << msg << "\n> " << current_input;
            std::cout.flush();
        }
        else {
            if (is_connected) {
                std::cout << "\n❌ Server closed connection.\n";
                is_connected = false;
            }
            break;
        }
    }
}

void BroadcastClient::inputLoop() {
    while (is_connected) {
        if (_kbhit()) {
            char c = _getch();

            if (c == '\r') { // Клавиша Enter
                std::cout << std::endl;
                std::string msg;
                {
                    std::lock_guard<std::mutex> lock(input_mutex);
                    msg = current_input;
                    current_input.clear();
                }

                if (msg == "quit") {
                    is_connected = false;
                    current_input = "quit";
                    break;
                }

                if (!msg.empty()) {
                    sendMsg(client_socket, msg);
                }
                std::cout << "> ";
            }
            else if (c == '\b') { // Клавиша Backspace
                std::lock_guard<std::mutex> lock(input_mutex);
                if (!current_input.empty()) {
                    current_input.pop_back();
                    std::cout << "\b \b"; // Затираем на экране 1 символ
                }
            }
            else if (c >= 32 && c <= 126) { // Печатаемые символы
                std::lock_guard<std::mutex> lock(input_mutex);
                current_input += c;
                std::cout << c;
            }
        }
        else {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
}

