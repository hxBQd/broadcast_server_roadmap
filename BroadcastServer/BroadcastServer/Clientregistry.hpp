#pragma once
#include <vector>
#include <string>
#include <mutex>
#include <winsock2.h>
#include "ClientInfo.hpp"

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
    // локом (это важно: раздельные "проверить" + "добавить" были бы race
    // condition между двумя одновременно подключающимися клиентами).
    // Возвращает false, если ник уже занят — в этом случае клиент НЕ добавлен.
    bool tryRegister(SOCKET socket, const std::string& nickname);

    // Удаляет клиента с указанным сокетом (вызывается из потока
    // конкретного клиента при его отключении — см. ответ ‹11›).
    void remove(SOCKET socket);

    // Рассылает сообщение всем клиентам, кроме excludeSocket
    // (excludeSocket == INVALID_SOCKET -> разослать вообще всем).
    void broadcast(const std::string& message, SOCKET excludeSocket = INVALID_SOCKET);

    // Принудительно закрывает сокеты всех клиентов и очищает список
    // (используется при остановке сервера — см. ответ ‹8›).
    void closeAll();

private:
    std::vector<ClientInfo> clients_;
    std::mutex mutex_;
};