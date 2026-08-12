#pragma once
#include <string>
#include <winsock2.h>

// Отвечает ровно за одну вещь: как сообщение едет по TCP-сокету
// (framing по разделителю '\n'). Ничего не знает ни про клиентов,
// ни про сервер, ни про бизнес-логику чата — чистый I/O-слой,
namespace protocol {

    // Баг (был): recvMsg() читала байты в цикле без верхней границы —
    // клиент (в т.ч. злонамеренный), не отправляя '\n', мог заставить
    // out_msg расти бесконечно, съедая всю память процесса (DoS). Лимит
    // защищает и приём обычных сообщений чата, и приём ника при
    // хэндшейке (оба идут через recvMsg). Значение с большим запасом:
    // выше, чем любое реалистичное сообщение чата или ник, но конечное.
    inline constexpr std::size_t kMaxMessageLength = 1024 * 1024; // 1 МБ

    bool sendMsg(SOCKET sock, const std::string& msg);
    bool recvMsg(SOCKET sock, std::string& out_msg);

} // namespace protocol
