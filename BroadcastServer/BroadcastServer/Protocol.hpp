#pragma once
#include <string>
#include <winsock2.h>

// Отвечает ровно за одну вещь: как сообщение едет по TCP-сокету
// (framing по разделителю '\n'). Ничего не знает ни про клиентов,
// ни про сервер, ни про бизнес-логику чата — чистый I/O-слой,
// аналог storage.py в task-tracker.
namespace protocol {

    bool sendMsg(SOCKET sock, const std::string& msg);
    bool recvMsg(SOCKET sock, std::string& out_msg);

} // namespace protocol
