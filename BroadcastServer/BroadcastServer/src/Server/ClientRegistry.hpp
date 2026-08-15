#pragma once
#include <vector>
#include <string>
#include <mutex>
#include <atomic>
#include <optional>
#include <functional>
#include <winsock2.h>
#include "Server/ClientInfo.hpp"

// Потокобезопасное хранилище подключённых клиентов + вся "бизнес-логика"
// чата: уникальность ников, рассылка, удаление при отключении.
class ClientRegistry {
public:
    // "Шов" (seam) для тестируемости: broadcast()/closeAll() реально
    // трогают Winsock (send/closesocket), а tryRegister()/remove() — нет
    // (они работают только со std::vector, без единого сетевого вызова).
    // Поэтому только для первых двух нужна точка подмены — сигнатуры
    // совпадают с protocol::sendMsg и closesocket соответственно.
    using SenderFn = std::function<bool(SOCKET, const std::string&)>;
    using CloserFn = std::function<void(SOCKET)>;

    // Продакшен: реальные Winsock-вызовы (protocol::sendMsg / closesocket).
    ClientRegistry();

    // Тесты: подменяем I/O на фейковые функции — см. ClientRegistryTests.cpp,
    // тесты broadcast_*/close_all_* для примера использования.
    ClientRegistry(SenderFn sender, CloserFn closer);

    // Атомарно проверяет уникальность ника и добавляет клиента под одним
    // локом (раздельные "проверить" + "добавить" были бы race condition
    // между двумя одновременно подключающимися клиентами).
    //
    // requestedNickname == "" -> клиент хочет анонимное имя: регистрация
    // ВСЕГДА успешна, имя генерируется здесь по монотонному счётчику
    // (гарантированно уникально среди активных подключений)
    //
    // requestedNickname != "" и уже занят -> возвращает std::nullopt,
    // клиент НЕ добавлен.
    //
    // Возвращает итоговое (может отличаться от запрошенного, если оно было
    // пустым) имя клиента при успехе.
    std::optional<std::string> tryRegister(SOCKET socket, const std::string& requestedNickname);

    // Удаляет клиента с указанным сокетом (вызывается из потока
    // конкретного клиента при его отключении)
    void remove(SOCKET socket);


    // Помечает клиента как полностью прошедшего хэндшейк — только после
    // этого он начинает получать broadcast()-сообщения. Вызывается сервером
    // сразу после успешной отправки ack клиенту (см. Server::performHandshake).
    // Баг (был): tryRegister() добавлял клиента в список рассылки СРАЗУ,
    // до отправки ack и до того, как клиентский receiveLoop() вообще
    // запускался. Другой клиент мог успеть отправить сообщение в этом
    // окне — оно оседало в TCP-буфере нового клиента непрочитанным и разом
    // "вываливалось" мусором, как только клиент наконец начинал читать.
    void markReady(SOCKET socket);


    // Рассылает сообщение всем клиентам, кроме excludeSocket
    // (excludeSocket == INVALID_SOCKET -> разослать вообще всем).
    void broadcast(const std::string& message, SOCKET excludeSocket = INVALID_SOCKET);

    // Принудительно закрывает сокеты всех клиентов и очищает список
    // (используется при остановке сервера).
    void closeAll();

private:
    std::vector<ClientInfo> clients_;
    std::mutex mutex_;
    std::atomic<unsigned long> anonymousCounter_{ 0 };
    SenderFn sender_;
    CloserFn closer_;
};
