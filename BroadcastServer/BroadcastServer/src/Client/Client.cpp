#include "Client/Client.hpp"
#include "Network/Protocol.hpp"
#include <iostream>
#include <thread>
#include <chrono>
#include <conio.h>
#include <ws2tcpip.h>

BroadcastClient::BroadcastClient(const std::string& host, int port)
    : host(host), port(port), client_socket(INVALID_SOCKET), is_connected(false) {}

void BroadcastClient::start() {
    // WSAStartup/WSACleanup теперь не здесь — см. WinsockGuard в main.cpp
    // (ответ ‹2›: это устраняет дублирование, которое раньше было и тут,
    // и в Server::start()).

    // Внешний цикл для авто-реконнекта.
    while (true) {
        client_socket = socket(AF_INET, SOCK_STREAM, 0);
        if (client_socket == INVALID_SOCKET) {
            // <1 Почему это не логируется ??? 
            // Мне кажется что такое тоже надо логать.
            // А как бы сделал реальный проф разраб?
            //Ты прав, просто выкинуть cerr — это уровень пет - проекта.
            //    Реальный разработчик сделал бы две вещи :
            //Использовал бы наш класс Logger который пишет в файл,
            // добавляя таймстемпы и уровни логов(INFO, ERROR, FATAL).
            //    Вывел бы реальную причину падения.В Windows(Winsock)
            // для этого нужно вызвать WSAGetLastError(), 
            // чтобы понять, почему именно сокет 
            // не создался(например, 
            // закончились дескрипторы).
            std::cerr << "\xE2\x9D\x8C Socket creation failed.\n";
            break;
            // 1>
        }

        sockaddr_in server_addr{};
        server_addr.sin_family = AF_INET;
        server_addr.sin_port = htons(static_cast<u_short>(port));
        inet_pton(AF_INET, host.c_str(), &server_addr.sin_addr);

        std::cout << "\xF0\x9F\x94\x8C Connecting to server at " << host << ":" << port << "...\n";

        if (connect(client_socket, reinterpret_cast<sockaddr*>(&server_addr), sizeof(server_addr)) == SOCKET_ERROR) {
            std::cout << "\xE2\x9D\x8C Server is unavailable. Please wait until it works...\n";
            closesocket(client_socket);
            // <2 Как думаешь реальный разработчик сделал бы 
            // какой-нибудь конфиг файл или const.cpp чтобы хранить 
            // константой время автореконекта ? Я считаю это 
            // хорошей практикой
            //Твое чутье тебя не подводит.Разбрасывать 3 по коду — плохая
            // практика.Если проект небольшой, профи вынесет это в константу
            // на уровне класса или файла :
            //constexpr auto RECONNECT_DELAY = std::chrono::seconds(3);
            //Если это продакшен - сервер, такие вещи 100 % выносятся в
            // конфигурационный файл(JSON / YAML), чтобы админ мог поменять 
            // таймаут без перекомпиляции кода.
            std::this_thread::sleep_for(std::chrono::seconds(5));
            // 2>
            continue;
        }

        std::cout << "\xE2\x9C\x85 Successfully connected to the server!\n";
        if (nickname.empty()) {
            std::cout << "Enter your nickname: ";
            std::getline(std::cin, nickname);
            // <3 Как же ты меня заебал... Не смей убирать авторскую фичу с 
            // анонимным именем + номер_сокета, это хорошо, потому что если будет
            // куча того кто хочет присоединиться анонимно, 
            // они точно присоединяться - дублирования имён не будет
            if (nickname.empty()) nickname = "Anonymous" + std::to_string(client_socket);
        }

        protocol::sendMsg(client_socket, nickname);

        is_connected = true;
        current_input.clear();
        std::cout << "\nWelcome to the chat, " << nickname << "!\n";
        std::cout << "Type your messages below (or type 'quit' to exit):\n";
        std::cout << "--------------------------------------------------\n> ";

        // this thread starts automatically after 
        // this line of code executes
        std::thread receiver(&BroadcastClient::receiveLoop, this);

        inputLoop(); // Блокируем главный поток ручным вводом

        is_connected = false;
        closesocket(client_socket);
        // waits for finishing thread receiveLoop func
        if (receiver.joinable()) {
            receiver.join(); // then kill this thread
        }

        if (current_input == "quit") {
            break; // Если юзер сам вышел, рубим цикл навсегда
        }

        std::cout << "\xF0\x9F\x94\x84 Preparing to reconnect...\n";
        // <2
        std::this_thread::sleep_for(std::chrono::seconds(5));
        // 2>
    }
}

void BroadcastClient::receiveLoop() {
    std::string msg;
    while (is_connected) {
        if (protocol::recvMsg(client_socket, msg)) {
            if (msg.find("ERROR: Nickname already taken") != std::string::npos) {
                std::cout << "\n\xE2\x9D\x8C " << msg << "\n";
                nickname.clear();
                is_connected = false;
                break;
            }

            std::lock_guard<std::mutex> lock(input_mutex);
            std::cout << "\r                                                                                \r";
            std::cout << msg << "\n> " << current_input;
            std::cout.flush(); // принудительно записать на экран
        }
        else {
            if (is_connected) {
                std::cout << "\n\xE2\x9D\x8C Server closed connection.\n";
                is_connected = false;
            }
            break;
        }
    }
}

void BroadcastClient::inputLoop() {
    while (is_connected) {
        //Это платформозависимая(Windows) функция 
        // из <conio.h>.Расшифровывается как "keyboard hit".
        // Она проверяет, была ли нажата клавиша, не блокируя
        // при этом программу.Если бы ты использовал обычный
        // std::cin, твоя программа намертво зависла бы в 
        // ожидании ввода и не смогла бы выполнять другие
        // фоновые проверки в цикле.
        if (_kbhit()) {
            char c = _getch();

            if (c == '\r') {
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
                    protocol::sendMsg(client_socket, msg);
                }
                std::cout << "> ";
            }
            else if (c == '\b') {
                std::lock_guard<std::mutex> lock(input_mutex);
                if (!current_input.empty()) {
                    current_input.pop_back();
                    // visual hack to destroy symbol in cmd
                    std::cout << "\b \b";
                }
            }
            // Это таблица ASCII. 32 — это пробел. 
            // 126 — это тильда ~.Всё, что между ними
            // — это печатные символы(буквы, цифры, 
            // знаки препинания).Эта проверка отсекает 
            // служебные символы, типа нажатий стрелочек, 
            // Escape или функциональных клавиш(F1 - F12), 
            // чтобы они не лезли в строку чата как кракозябры.
            else if (
                (c >= 32 && c <= 126) || (c >= 53392 && c <= 53647)
             ) {
                std::lock_guard<std::mutex> lock(input_mutex);
                current_input += c;
                std::cout << c;
            }
        }
        else {
            // prevent CPU usage too much resources
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
}
