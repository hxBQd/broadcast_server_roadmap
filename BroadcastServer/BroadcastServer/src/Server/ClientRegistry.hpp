#pragma once
#include <vector>
#include <string>
#include <mutex>
#include <atomic>
#include <optional>
#include <winsock2.h>
#include "Server/ClientInfo.hpp"

// Потокобезопасное хранилище подключённых клиентов + вся "бизнес-логика"
// чата: уникальность ников, рассылка, удаление при отключении.
//
// Это прямой аналог TaskService из service.py — только вместо задач
// в JSON-файле здесь клиенты в памяти. Server больше не трогает
// std::vector<ClientInfo> напрямую — только через этот класс
// (см. ответы на вопросы ‹6›, ‹8›, ‹10›, ‹11›).
class ClientRegistry {
public:
    // Атомарно проверяет уникальность ника и добавляет клиента под одним
    // локом (раздельные "проверить" + "добавить" были бы race condition
    // между двумя одновременно подключающимися клиентами).
    //
    // requestedNickname == "" -> клиент хочет анонимное имя: регистрация
    // ВСЕГДА успешна, имя генерируется здесь по монотонному счётчику
    // (гарантированно уникально среди активных подключений — в отличие от
    // локального SOCKET-хэндла клиента, который не unique между процессами,
    // см. ответ на TODO 11).
    //
    // requestedNickname != "" и уже занят -> возвращает std::nullopt,
    // клиент НЕ добавлен.
    //
    // Возвращает итоговое (может отличаться от запрошенного, если оно было
    // пустым) имя клиента при успехе.
    std::optional<std::string> tryRegister(SOCKET socket, const std::string& requestedNickname);

    // Удаляет клиента с указанным сокетом (вызывается из потока
    // конкретного клиента при его отключении — см. ответ ‹11› из первого раунда).
    void remove(SOCKET socket);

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
};

// 1