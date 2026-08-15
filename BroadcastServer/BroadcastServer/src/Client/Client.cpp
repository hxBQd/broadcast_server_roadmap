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
#include <windows.h>   // добавить к остальным include (conio.h можно убрать, больше не нужен)
#include <ws2tcpip.h>
#include <cstdlib>

namespace {
    // Один Unicode-символ (UTF-16 code unit) -> его UTF-8 представление.
    // Не зависит от кодовой страницы консоли вообще — WideCharToMultiByte
    // с CP_UTF8 всегда даёт один и тот же корректный результат для любого
    // символа, независимо от региональных настроек Windows на этой машине.
    std::string utf16CharToUtf8(wchar_t wc) {
        if (wc == 0) return {};
        char buf[4] = {};
        int len = WideCharToMultiByte(CP_UTF8, 0, &wc, 1, buf, sizeof(buf), nullptr, nullptr);
        return (len > 0) ? std::string(buf, len) : std::string();
    }

    // Тот же паттерн, что и в Server.cpp: глобальный указатель на "текущий"
    // объект + свободная функция-колбэк, потому что SetConsoleCtrlHandler
    // принимает только обычный указатель на функцию, не метод класса.
    std::atomic<BroadcastClient*> g_client{ nullptr };

    BOOL WINAPI ConsoleCtrlHandler(DWORD ctrlType) {
        if (ctrlType == CTRL_C_EVENT || ctrlType == CTRL_CLOSE_EVENT) {
            if (BroadcastClient* client = g_client.load()) {
                client->handleAbort();
            }
            return TRUE;
        }
        return FALSE;
    }
}

BroadcastClient::BroadcastClient(const std::string& host, int port)
    : host(host), port(port), client_socket(INVALID_SOCKET), is_connected(false) {
    g_client.store(this);
}

BroadcastClient::~BroadcastClient() {
    g_client.store(nullptr);
}

void BroadcastClient::start() {
    // WSAStartup/WSACleanup — не здесь, см. WinsockGuard в main.cpp.

    // у клиента теперь тоже есть файловый лог, симметрично
    // серверу (свой файл, чтобы не перемешивать с server_log.txt при
    // локальном тестировании, когда оба процесса живут рядом).
    Logger::Init(paths::resolveNextToExecutable(config::kDefaultClientLogFileName));

    SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);

    auto reconnectDelay = config::kReconnectDelayInitial;

    // Внешний цикл для авто-реконнекта.
    while (true) {
        client_socket = socket(AF_INET, SOCK_STREAM, 0);
        if (client_socket == INVALID_SOCKET) {
            // просто std::cerr — действительно уровень
            // pet-проекта. Через Logger получаем таймстемп + уровень +
            // реальную причину падения (WSAGetLastError — конкретный код
            // ошибки Winsock, а не общее "не сработало").
            Logger::Log("ERROR", "Socket creation failed. WSAGetLastError: " +
                std::to_string(WSAGetLastError()), static_cast<std::uintptr_t>(client_socket));
            std::cerr << "\xE2\x9D\x8C Socket creation failed.\n";
            break;
        }

        sockaddr_in server_addr{};
        server_addr.sin_family = AF_INET;
        server_addr.sin_port = htons(static_cast<u_short>(port));
        inet_pton(AF_INET, host.c_str(), &server_addr.sin_addr);

        std::cout << "\xF0\x9F\x94\x8C Connecting to server at " << host << ":" << port << "...\n";

        // явный таймаут на connect(), чтобы недостижимый
        // хост не "вешал" консоль на системный TCP-таймаут.
        bool connected = net::connectWithTimeout(
            client_socket,
            reinterpret_cast<sockaddr*>(&server_addr),
            sizeof(server_addr),
            config::kConnectTimeout
        );

        if (!connected) {
            Logger::Log("WARN", "Connect to " + host + ":" + std::to_string(port) +
                " failed or timed out. WSAGetLastError: " + std::to_string(WSAGetLastError()), static_cast<std::uintptr_t>(client_socket));

            std::cout << "\xE2\x9D\x8C Server is unavailable. Retrying in "
                << reconnectDelay.count() << " sec...\n";

            closesocket(client_socket);

            // экспоненциальный backoff вместо фиксированной
            // паузы — растим задержку, но не бесконечно (до kReconnectDelayMax).
            std::this_thread::sleep_for(reconnectDelay);

            // Ответ на "reconnectDelay = std::min(...)" в старой версии:
            // арифметика backoff теперь вынесена в client_logic::nextBackoffDelay
            // (Client/ClientLogic.cpp) и покрыта юнит-тестами напрямую —
            // см. ClientLogicTests.cpp.
            reconnectDelay = client_logic::nextBackoffDelay(reconnectDelay);

            continue;
        }

        reconnectDelay = config::kReconnectDelayInitial; // сбрасываем backoff после успеха

        Logger::Log("INFO", "Connected to " + host + ":" + std::to_string(port),
            static_cast<std::uintptr_t>(client_socket));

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
        // тут может уже получать сообщения из-за tryRegister

        // std::cout << "Sleep for 15 seconds...\n";
        // std::this_thread::sleep_for(std::chrono::seconds(15));

        std::string handshakeReply;
        if (!protocol::recvMsg(client_socket, handshakeReply)) {
            Logger::Log("DISCONNECT", "Server closed connection during handshake.",
                static_cast<std::uintptr_t>(client_socket));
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
            Logger::Log("WARN", "Nickname '" + requestedNickname + "' rejected: " + handshakeReply,
                static_cast<std::uintptr_t>(client_socket));
            std::cout << "\n\xE2\x9D\x8C " << handshakeReply << "\n";
            nickname.clear();
            closesocket(client_socket);
            continue; // сразу заново спросим ник, без задержки — это не сетевая ошибка
        }


        nickname = handshakeResult.nickname;
        Logger::Log("INFO", "Handshake successful. Nickname assigned: " + nickname,
            static_cast<std::uintptr_t>(client_socket));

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
            Logger::Log("INFO", "User quit. " + nickname + " disconnected.",
                static_cast<std::uintptr_t>(client_socket));
            break; // Если юзер сам вышел, рубим цикл навсегда
        }

        std::cout << "\xF0\x9F\x94\x84 Preparing to reconnect...\n";
        std::this_thread::sleep_for(reconnectDelay);
    }
}

void BroadcastClient::handleAbort() {
    // Ctrl+C прилетает в отдельном системном потоке-обработчике, а не в
    // потоках inputLoop()/receiveLoop() — те в этот момент почти наверняка
    // заблокированы в системных вызовах (recv()/ReadConsoleInput()/
    // sleep_for() в цикле реконнекта) и физически не могут сами быстро
    // отреагировать на флаг остановки. Аккуратный join() этих потоков —
    // отдельная большая задача (нужно будить их через closesocket()/
    // CancelSynchronousIo и т.п.), поэтому здесь — как и для CTRL_CLOSE_EVENT,
    // где Windows и так даёт процессу секунды на завершение, — фиксируем факт
    // аварийного выхода в лог и сразу завершаем процесс.
    Logger::Log("INFO", "User abort connection. " +
        (nickname.empty() ? std::string("<unregistered>") : nickname) + " disconnected.",
        static_cast<std::uintptr_t>(client_socket));
    Logger::Shutdown(); // гарантированно сбросить и закрыть файл лога перед выходом
    std::exit(0);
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
                Logger::Log("DISCONNECT", "Server closed connection.",
                    static_cast<std::uintptr_t>(client_socket));
                std::cout << "\n\xE2\x9D\x8C Server closed connection.\n";
                is_connected = false;
            }
            break;
        }
    }
}

void BroadcastClient::inputLoop() {
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);

    while (is_connected) {
        DWORD eventsAvailable = 0;
        // Аналог _kbhit(), но для событий консоли, а не только клавиш.
        if (!GetNumberOfConsoleInputEvents(hIn, &eventsAvailable) || eventsAvailable == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            continue;
        }

        INPUT_RECORD record;
        DWORD read = 0;
        if (!ReadConsoleInputW(hIn, &record, 1, &read) || read == 0) {
            continue;
        }

        // Интересуют только реальные нажатия (не отпускания клавиш и не
        // события мыши/ресайза окна, которые тоже приходят через эту очередь).
        if (record.EventType != KEY_EVENT || !record.Event.KeyEvent.bKeyDown) {
            continue;
        }

        const WORD vk = record.Event.KeyEvent.wVirtualKeyCode;
        const wchar_t wc = record.Event.KeyEvent.uChar.UnicodeChar;

        if (vk == VK_RETURN) {
            std::string msg;
            {
                // std::endl и захват/очистка current_input теперь в ОДНОМ локе —
                // так же, как это делает receiveLoop() при перерисовке строки.
                // Раньше std::cout << std::endl уходил на экран ДО лока и мог
                // перемешаться с параллельной перерисовкой из receiveLoop(),
                // из-за чего сообщение визуально "пропадало", хотя реально
                // уходило на сервер (current_input захватывался корректно).
                std::lock_guard<std::mutex> lock(input_mutex);
                std::cout << std::endl;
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

            {
                std::lock_guard<std::mutex> lock(input_mutex);
                std::cout << "> ";
            }
        }
        else if (vk == VK_BACK) {
            std::lock_guard<std::mutex> lock(input_mutex);
            if (!current_input.empty()) {
                // Стираем последний СИМВОЛ UTF-8, а не последний байт —
                // иначе backspace на кириллице будет откусывать половину
                // буквы и портить дальнейшую строку.
                size_t cut = current_input.size() - 1;
                while (cut > 0 && (static_cast<unsigned char>(current_input[cut]) & 0xC0) == 0x80) {
                    --cut;
                }
                current_input.erase(cut);
                std::cout << "\b \b";
            }
        }
        else if (wc != 0 && wc >= 32 && wc != 127) {
            // Настоящий Unicode-символ от ОС — любой язык, без всякой
            // зависимости от кодовой страницы. Стрелки/F-клавиши/Shift и
            // т.п. сюда не попадают вообще, потому что у них wc == 0 —
            // никакого угадывания по префиксным байтам больше нет.
            std::string utf8Fragment = utf16CharToUtf8(wc);
            std::lock_guard<std::mutex> lock(input_mutex);
            current_input += utf8Fragment;
            std::cout << utf8Fragment;
        }
        // Иначе (стрелки/F-клавиши/модификаторы без символа) — молча игнорируем.
    }
}