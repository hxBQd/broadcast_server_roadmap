#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <winsock2.h>
#include "Server/ClientRegistry.hpp"

// Отвечает только за транспортный уровень: слушать порт, принимать
// соединения, гонять цикл чтения на клиента. Вся логика "кто
// подключён / кому разослать" делегирована в ClientRegistry
// (см. ответ на вопрос ‹6›).
class BroadcastServer {
public:
    explicit BroadcastServer(int port);
    ~BroadcastServer();

    void start();
    void stop();

    BroadcastServer(const BroadcastServer&) = delete;
    BroadcastServer& operator=(const BroadcastServer&) = delete;

private:
    void handleClient(SOCKET client_socket);

    // Разбивка handleClient на именованные шаги — ответ на ‹9›:
    // это не "переиспользуемые обёртки", а декомпозиция одного
    // перегруженного метода на читаемые именованные шаги.
    bool performHandshake(SOCKET client_socket, std::string& out_nickname);
    void messageLoop(SOCKET client_socket, const std::string& nickname);

    // Баг: detached-потоки handleClient() держат "сырой" this и не
    // джойнятся — stop() форсированно рвёт клиентские сокеты и сразу
    // возвращает управление, не дожидаясь, пока эти потоки реально
    // доработают до конца. Если в этот момент ~BroadcastServer() уже
    // уничтожил registry_ (тот же объект, что этот же поток может ещё
    // трогать через registry_.remove()/broadcast()) — это use-after-free.
    //
    // Фикс: считаем активные handleClient()-потоки (increment на входе,
    // decrement + notify на выходе — см. Server.cpp) и в stop() реально
    // ждём, пока счётчик не станет 0, прежде чем позволить registry_
    // (и всему объекту) быть уничтоженным.
    void onHandlerStarted();
    void onHandlerFinished();

    int port_;
    SOCKET server_socket_;
    std::atomic<bool> is_running_;
    std::atomic<bool> stopping_;
    ClientRegistry registry_;


    int activeHandlers_ = 0;
    std::mutex handlersMutex_;
    std::condition_variable handlersCv_;
};