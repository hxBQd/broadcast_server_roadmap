#include "Server/Server.hpp"
#include "Core/Logger.hpp"
#include "Network/Protocol.hpp"
#include "Core/HandshakeProtocol.hpp"
#include "Core/PathUtils.hpp"
#include "Core/Config.hpp"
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
    : port_(port), server_socket_(INVALID_SOCKET), is_running_(false), stopping_(false) {
    g_server.store(this);
}

void BroadcastServer::onHandlerStarted() {
    std::lock_guard<std::mutex> lock(handlersMutex_);
    ++activeHandlers_;
}

void BroadcastServer::onHandlerFinished() {
    {
        std::lock_guard<std::mutex> lock(handlersMutex_);
        --activeHandlers_;
    }
    // notify вне лока — не обязательно, но так предпочтительнее (поток,
    // который проснётся в wait(), сразу сможет забрать лок, а не будет
    // тут же спотыкаться об него ещё раз).
    handlersCv_.notify_all();
}

BroadcastServer::~BroadcastServer() {
    stop();
    g_server.store(nullptr);
}

void BroadcastServer::start() {
    // Ответ на TODO 8: раньше "server_log.txt" был относительным путём,
    // который резолвился ОС относительно CWD — а CWD у процесса разный
    // в зависимости от способа запуска (F5 в VS vs запуск .exe из cmd).
    // Теперь лог всегда лежит рядом с .exe, независимо от того, откуда
    // его запустили.
    Logger::Init(paths::resolveNextToExecutable(config::kDefaultLogFileName));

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

        // Считаем поток "начатым" ДО .detach(), а не изнутри самого потока —
        // иначе stop() мог бы успеть проверить activeHandlers_ == 0 и начать
        // разрушать registry_ ДО того, как только что созданный поток вообще
        // успеет исполнить свою первую строчку и сам себя посчитать.
        onHandlerStarted();

        std::thread(&BroadcastServer::handleClient, this, client_socket).detach();
    }

    closesocket(server_socket_);
}

void BroadcastServer::stop() {
    // Ответ на TODO 12 (дубли "Server shut down gracefully" в логе):
    // stop() раньше мог быть вызван дважды за один прогон — один раз из
    // ConsoleCtrlHandler (Ctrl+C, выполняется ОС в отдельном потоке!),
    // и ещё раз из деструктора ~BroadcastServer(), когда start() уже
    // вернул управление в main() и объект server уничтожается. Оба
    // вызова честно выполняли всё тело функции заново, включая повторный
    // Logger::Log в конце — отсюда дублирующаяся строка в логе.
    //
    // compare_exchange_strong гарантирует, что тело функции реально
    // выполнится ровно один раз, даже если stop() дёрнут из двух разных
    // потоков одновременно (что здесь буквально и происходит: главный
    // поток через деструктор, и отдельный OS-поток через Ctrl-обработчик).


    // Важно: сами шаги остановки (закрыть сокеты, разослать closeAll,
    // написать в лог "shut down gracefully") должны выполниться РОВНО
    // ОДИН раз — за это отвечает compare_exchange_strong, как и раньше.
    //
    // Но ОЖИДАНИЕ завершения detached-потоков handleClient() (см. ниже)
    // обязано выполняться при КАЖДОМ вызове stop(), а не только у того,
    // кто выиграл compare_exchange. Иначе получился бы ровно тот же баг
    // use-after-free, только на шаг позже: stop() чаще всего дёргают из
    // ДВУХ разных мест почти одновременно — из ConsoleCtrlHandler (Ctrl+C,
    // отдельный OS-поток) и из ~BroadcastServer() (главный поток, сразу
    // после того как start() вернул управление в main()). Если бы второй
    // вызов (из деструктора) выходил сразу через return, не дожидаясь
    // завершения хендлеров, — главный поток мог бы начать разрушать
    // registry_ ДО того, как первый вызов (в чужом OS-потоке) вообще
    // успел бы до этого места достояться. Поэтому ожидание вынесено НИЖЕ
    // compare_exchange и выполняется безусловно для любого вызова.
    bool expected = false;
    if (stopping_.compare_exchange_strong(expected, true)) {
        is_running_ = false;
        if (server_socket_ != INVALID_SOCKET) {
            closesocket(server_socket_);
            server_socket_ = INVALID_SOCKET;
        }

        registry_.closeAll();

        Logger::Log("INFO", "\xF0\x9F\x91\x8B Server shut down gracefully.");
    }

    // Баг (use-after-free): раньше stop() возвращал управление сразу после
    // closeAll(), не дожидаясь, пока detached-потоки handleClient() реально
    // доработают до конца. closeAll() лишь рвёт им сокеты — это заставляет
    // их recv()/send() вернуть ошибку "почти сразу", но НЕ гарантирует,
    // что поток к этому моменту уже физически исполнился до конца функции.
    // Раз stop() — это то, после чего в main.cpp объект server сносится
    // (~BroadcastServer уничтожает registry_), мы обязаны быть уверены,
    // что ни один поток больше не трогает registry_/this, прежде чем
    // отсюда выйти. Ждём, пока activeHandlers_ не станет 0. Выполняется
    // безусловно (см. пояснение выше) — если хендлеров уже нет, ждать
    // не придётся, wait() сразу пройдёт проверку предиката и вернётся.
    std::unique_lock<std::mutex> lock(handlersMutex_);
    handlersCv_.wait(lock, [this] { return activeHandlers_ == 0; });
}

bool BroadcastServer::performHandshake(SOCKET client_socket, std::string& out_nickname) {
    std::string requestedNickname;
    if (!protocol::recvMsg(client_socket, requestedNickname)) {
        Logger::Log("DISCONNECT", "Client disconnected before handshake.",
            static_cast<std::uintptr_t>(client_socket));
        return false;
    }

    // имя (в т.ч. анонимное) теперь генерирует сервер —
    // requestedNickname может быть пустой строкой, это ожидаемо и валидно.
    auto assignedNickname = registry_.tryRegister(client_socket, requestedNickname);
    if (!assignedNickname) {
        protocol::sendMsg(client_socket, handshake::kNicknameTakenError);
        Logger::Log("ERROR", "Nickname collision for: " + requestedNickname,
            static_cast<std::uintptr_t>(client_socket));
        return false;
    }

    // Сообщаем клиенту его итоговое имя — важно, если requestedNickname
    // была пустой и сервер сам придумал "AnonymousN".
    protocol::sendMsg(client_socket, 
        std::string(handshake::kNicknameAckPrefix) + *assignedNickname);

    // Только теперь клиент начинает получать broadcast()-сообщения — см.
    // комментарий к markReady() в ClientRegist\ry.hpp про гонку до этого фикса.
    registry_.markReady(client_socket);

    out_nickname = *assignedNickname;
    return true;
}

void BroadcastServer::messageLoop(SOCKET client_socket, const std::string& nickname) {
    std::string message;
    while (is_running_) {
        if (!protocol::recvMsg(client_socket, message)) {
            // Ответ на TODO 12 (ложный DISCONNECT у клиента, который не
            // отключался): когда сервер останавливается, stop() форсированно
            // закрывает все клиентские сокеты через registry_.closeAll() —
            // это происходит в ДРУГОМ потоке (Ctrl-обработчике), пока этот
            // поток блокирован в recv() внутри protocol::recvMsg. closesocket()
            // из другого потока обрывает recv(), и recvMsg() возвращает false —
            // с точки зрения этого потока это неотличимо от того, что клиент
            // сам разорвал соединение. Разделяем эти два случая по is_running_:
            // если сервер уже не в рабочем состоянии — значит, это не клиент
            // отключился, а сервер сам его отключил при остановке.
            if (is_running_) {
                Logger::Log("DISCONNECT", nickname + " disconnected.",
                    static_cast<std::uintptr_t>(client_socket));
            }
            else {
                Logger::Log("DISCONNECT", nickname + " connection closed (server shutdown).",
                    static_cast<std::uintptr_t>(client_socket));
            }
            break;
        }

        std::string formatted_msg = "Client [" + nickname + "]: " + message;
        Logger::Log("MESSAGE", formatted_msg, static_cast<std::uintptr_t>(client_socket));
        registry_.broadcast(formatted_msg, client_socket);
    }
}

void BroadcastServer::handleClient(SOCKET client_socket) {

    // RAII-страховка: onHandlerFinished() обязан вызваться на ЛЮБОМ выходе
    // из этой функции (ранний return при неудачном хэндшейке, обычный
    // конец функции, или даже если что-то бросит исключение) — иначе
    // счётчик activeHandlers_ никогда не дойдёт до 0, и stop() зависнет
    // навсегда в ожидании потока, который на самом деле уже закончился.

    struct HandlerGuard {
        BroadcastServer* self;
        ~HandlerGuard() { self->onHandlerFinished(); }
    } guard{ this };


    std::string nickname;

    if (!performHandshake(client_socket, nickname)) {
        closesocket(client_socket);
        return;
    }

    Logger::Log("INFO", nickname + " joined.", static_cast<std::uintptr_t>(client_socket));
    registry_.broadcast("\xF0\x9F\x93\xA2 " + nickname + " joined the chat!", client_socket);

    messageLoop(client_socket, nickname);

    registry_.remove(client_socket);

    registry_.broadcast("\xF0\x9F\x9A\xAA " + nickname + " left the chat.", INVALID_SOCKET);
    closesocket(client_socket);
}
