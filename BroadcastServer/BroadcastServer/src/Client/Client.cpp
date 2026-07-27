#define NOMINMAX // Добавляем сюда!

#include "Client/Client.hpp"
#include "Client/ClientLogic.hpp"
#include "Network/Protocol.hpp"
#include "Core/HandshakeProtocol.hpp"
#include "Network/NetUtils.hpp"
#include "Core/Config.hpp"
#include "Core/Logger.hpp"
#include "Core/PathUtils.hpp"
#include <iostream>
#include <thread>
#include <chrono>
#include <algorithm>
#include <conio.h>
#include <ws2tcpip.h>

BroadcastClient::BroadcastClient(const std::string& host, int port)
    : host(host), port(port), client_socket(INVALID_SOCKET), is_connected(false) {}

void BroadcastClient::start() {
    // WSAStartup/WSACleanup — не здесь, см. WinsockGuard в main.cpp.

    // Ответ на "<1>": у клиента теперь тоже есть файловый лог, симметрично
    // серверу (свой файл, чтобы не перемешивать с server_log.txt при
    // локальном тестировании, когда оба процесса живут рядом).
    Logger::Init(paths::resolveNextToExecutable(config::kDefaultClientLogFileName));

    auto reconnectDelay = config::kReconnectDelayInitial;

    // Внешний цикл для авто-реконнекта.
    while (true) {
        client_socket = socket(AF_INET, SOCK_STREAM, 0);
        if (client_socket == INVALID_SOCKET) {
            // Ответ на "<1>": просто std::cerr — действительно уровень
            // pet-проекта. Через Logger получаем таймстемп + уровень +
            // реальную причину падения (WSAGetLastError — конкретный код
            // ошибки Winsock, а не общее "не сработало").
            Logger::Log("ERROR", "Socket creation failed. WSAGetLastError: " +
                std::to_string(WSAGetLastError()));
            std::cerr << "\xE2\x9D\x8C Socket creation failed.\n";
            break;
        }

        sockaddr_in server_addr{};
        server_addr.sin_family = AF_INET;
        server_addr.sin_port = htons(static_cast<u_short>(port));
        inet_pton(AF_INET, host.c_str(), &server_addr.sin_addr);

        std::cout << "\xF0\x9F\x94\x8C Connecting to server at " << host << ":" << port << "...\n";

        // Ответ на TODO 14: явный таймаут на connect(), чтобы недостижимый
        // хост не "вешал" консоль на системный TCP-таймаут.
        bool connected = net::connectWithTimeout(
            client_socket,
            reinterpret_cast<sockaddr*>(&server_addr),
            sizeof(server_addr),
            config::kConnectTimeout);

        if (!connected) {
            Logger::Log("WARN", "Connect to " + host + ":" + std::to_string(port) +
                " failed or timed out. WSAGetLastError: " + std::to_string(WSAGetLastError()));

            std::cout << "\xE2\x9D\x8C Server is unavailable. Retrying in "
                << reconnectDelay.count() << " sec...\n";

            closesocket(client_socket);

            // Ответ на TODO 9: экспоненциальный backoff вместо фиксированной
            // паузы — растим задержку, но не бесконечно (кап на kReconnectDelayMax).
            std::this_thread::sleep_for(reconnectDelay);

            // Ответ на "reconnectDelay = std::min(...)" в старой версии:
            // арифметика backoff теперь вынесена в client_logic::nextBackoffDelay
            // (Client/ClientLogic.cpp) и покрыта юнит-тестами напрямую —
            // см. ClientLogicTests.cpp.
            reconnectDelay = client_logic::nextBackoffDelay(reconnectDelay);

            continue;
        }

        reconnectDelay = config::kReconnectDelayInitial; // сбрасываем backoff после успеха

        std::cout << "\xE2\x9C\x85 Successfully connected to the server!\n";

        std::string requestedNickname;
        if (nickname.empty()) {
            std::cout << "Enter your nickname (leave empty for an auto-generated one): ";
            std::getline(std::cin, requestedNickname);
        }
        else {
            requestedNickname = nickname;
        }

        // Ответ на TODO 11: больше не придумываем "Anonymous"+свой локальный
        // SOCKET-хэндл на клиенте (он не unique между разными процессами —
        // отсюда и была коллизия имён). Шлём как есть (может быть пустой
        // строкой), финальное имя назначает сервер и присылает в ack.
        protocol::sendMsg(client_socket, requestedNickname);

        std::string handshakeReply;
        if (!protocol::recvMsg(client_socket, handshakeReply)) {
            std::cout << "\xE2\x9D\x8C Server closed connection during handshake.\n";
            closesocket(client_socket);
            std::this_thread::sleep_for(reconnectDelay);
            continue;
        }

        // Разбор ответа хэндшейка вынесен в client_logic::parseHandshakeReply —
        // чистая строковая логика без единого сокета, полностью покрыта
        // тестами (ClientLogicTests.cpp), в отличие от остального start().
        auto handshakeResult = client_logic::parseHandshakeReply(handshakeReply, requestedNickname);
        if (handshakeResult.outcome == client_logic::HandshakeOutcome::NicknameTaken) {
            std::cout << "\n\xE2\x9D\x8C " << handshakeReply << "\n";
            nickname.clear();
            closesocket(client_socket);
            continue; // сразу заново спросим ник, без задержки — это не сетевая ошибка
        }


        nickname = handshakeResult.nickname;

        //std::string ackPrefix = handshake::kNicknameAckPrefix;
        //if (handshakeReply.rfind(ackPrefix, 0) == 0) {
        //    nickname = handshakeReply.substr(ackPrefix.size());
        //}
        //else {
        //    nickname = requestedNickname; // неожиданный формат ack — fallback
        //}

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
        std::this_thread::sleep_for(reconnectDelay);
    }
}

void BroadcastClient::receiveLoop() {
    std::string msg;
    while (is_connected) {
        if (protocol::recvMsg(client_socket, msg)) {
            std::lock_guard<std::mutex> lock(input_mutex);
            std::cout << "\r                                                                                \r";
            std::cout << msg << "\n> " << current_input;
            std::cout.flush();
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
        if (_kbhit()) {
            // Ответ на TODO 15: _getch() возвращает int, но кладём в char —
            // на MSVC char знаковый, поэтому байты кириллицы (0x80-0xFF в
            // консольной кодовой странице) превращались в отрицательные
            // числа и не проходили проверку ">= 32". unsigned char чинит это.
            int raw = _getch();

            // Стрелки/F-клавиши в conio.h приходят как ДВЕ последовательные
            // "нажатия": первая — служебный префикс 0x00 или 0xE0, вторая —
            // код самой клавиши. Раньше это отсеивалось случайно верхней
            // границей диапазона (126) — но эта же граница резала кириллицу.
            // Явно съедаем оба байта расширенной клавиши и игнорируем их.
            //if (raw == 0 || raw == 0xE0) {
            if (client_logic::isExtendedKeyPrefix(raw)) {
                _getch(); // второй байт последовательности — не нужен, просто съедаем
                continue;
            }

            unsigned char c = static_cast<unsigned char>(raw);

            // Ответ на твой вопрос в коде ("когда вызывается этот код"):
            // _getch() в консоли Windows возвращает Enter как '\r' (0x0D),
            // а НЕ '\n' (0x0A) — это особенность именно "сырого" консольного
            // ввода (conio.h), в отличие от буферизованного потокового
            // ввода (например, std::cin), где Enter обычно приходит как
            // '\n' после трансляции концов строк. Так что это не редкий
            // граничный случай — это ОСНОВНОЙ путь: срабатывает буквально
            // каждый раз, когда пользователь нажимает Enter, чтобы
            // отправить сообщение.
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
                    std::cout << "\b \b";
                }
            }
            // 32-126: печатаемый ASCII (латиница, цифры, пунктуация).
            // 128-255: печатаемые байты в текущей консольной кодовой
            // странице (кириллица в CP866/CP1251 и т.п.). 127 (DEL) и
            // диапазон 1-31 (управляющие символы кроме уже обработанных
            // \r и \b) осознанно исключены.
            //else if ((c >= 32 && c <= 126) || c >= 128) {
            else if (client_logic::isAcceptablePrintableChar(c)) {
                std::lock_guard<std::mutex> lock(input_mutex);
                current_input += static_cast<char>(c);
                std::cout << static_cast<char>(c);
            }
        }
        else {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }
}
