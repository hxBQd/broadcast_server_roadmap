#include "TestRunner.hpp"
#include "Network/Protocol.hpp"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <string>

// === Почему тут настоящие сокеты, а не фейки (в отличие от ClientRegistryTests) ===
//
// Protocol.cpp — это САМ слой ввода-вывода (см. карту модулей в README:
// "Protocol.hpp/cpp — аналог storage.py"). У ClientRegistry был смысл
// подменять I/O на фейк, потому что там I/O — чужая, заимствованная
// обязанность (бизнес-логика регистрации клиентов не должна знать про
// байты в сокете). А здесь сам предмет теста — ПРАВИЛА этого байтового
// протокола (где кончается сообщение, как режутся \r\n, что происходит
// при разрыве соединения). Подменить send()/recv() фейком значило бы
// протестировать не Protocol, а собственную имитацию TCP — бессмысленно.
// Поэтому тут нужна настоящая пара живых сокетов, просто не через целый
// BroadcastServer (это было бы уже интеграционным тестом уровня выше,
// см. ServerIntegrationTests.cpp), а напрямую — минимальная реальная
// TCP-пара на loopback, без единого лишнего модуля вокруг.

namespace {

    // Создаёт пару РЕАЛЬНЫХ, уже соединённых TCP-сокетов на 127.0.0.1
    // через эфемерный порт (bind на порт 0 -> ОС сама выбирает свободный).
    // Всё синхронно в одном потоке: connect() на loopback к уже слушающему
    // сокету заходит в очередь accept() ещё до возврата из connect(),
    // так что отдельный поток тут не нужен — в отличие от
    // ServerIntegrationTests.cpp, где сервер реально крутит бесконечный
    // accept()-цикл и обязан жить в фоновом потоке.
    bool makeLoopbackPair(SOCKET& outClientSide, SOCKET& outServerSide) {
        SOCKET listener = socket(AF_INET, SOCK_STREAM, 0);
        if (listener == INVALID_SOCKET) return false;

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // это просто 127.0.0.1
        addr.sin_port = 0; // 0 -> ОС сама назначит свободный порт

        if (bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
            closesocket(listener);
            return false;
        }
        if (listen(listener, 1) == SOCKET_ERROR) {
            closesocket(listener);
            return false;
        }

        int addrLen = sizeof(addr);
        if (getsockname(listener, reinterpret_cast<sockaddr*>(&addr), &addrLen) == SOCKET_ERROR) {
            closesocket(listener);
            return false;
        }

        SOCKET clientSide = socket(AF_INET, SOCK_STREAM, 0);
        if (clientSide == INVALID_SOCKET) {
            closesocket(listener);
            return false;
        }

        if (connect(clientSide, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
            closesocket(listener);
            closesocket(clientSide);
            return false;
        }

        sockaddr_in peerAddr{};
        int peerLen = sizeof(peerAddr);
        SOCKET serverSide = accept(listener, reinterpret_cast<sockaddr*>(&peerAddr), &peerLen);
        closesocket(listener); // слушающий сокет больше не нужен

        if (serverSide == INVALID_SOCKET) {
            closesocket(clientSide);
            return false;
        }

        outClientSide = clientSide;
        outServerSide = serverSide;
        return true;
    }

} // namespace

TEST_CASE(protocol_send_then_recv_roundtrip_simple_message) {
    SOCKET a, b;
    CHECK(makeLoopbackPair(a, b));

    CHECK(protocol::sendMsg(a, "hello"));

    std::string received;
    CHECK(protocol::recvMsg(b, received));
    CHECK(received == "hello");

    closesocket(a);
    closesocket(b);
}

TEST_CASE(protocol_two_messages_sent_back_to_back_are_correctly_separated) {
    // Это и есть причина, по которой framing вообще существует: TCP не
    // сохраняет границы сообщений — два send() подряд на loopback почти
    // гарантированно доедут до приёмника одним куском. recvMsg должен
    // сам найти первый '\n' и остановиться на нём, не "съедая" начало
    // второго сообщения.
    SOCKET a, b;
    CHECK(makeLoopbackPair(a, b));

    CHECK(protocol::sendMsg(a, "first"));
    CHECK(protocol::sendMsg(a, "second"));

    std::string firstReceived, secondReceived;
    CHECK(protocol::recvMsg(b, firstReceived));
    CHECK(firstReceived == "first");
    CHECK(protocol::recvMsg(b, secondReceived));
    CHECK(secondReceived == "second");

    closesocket(a);
    closesocket(b);
}

TEST_CASE(protocol_recv_strips_carriage_return) {
    // sendMsg сам никогда не добавляет '\r' — но recvMsg обязан корректно
    // обработать "\r\n" тоже, потому что кто-то по ту сторону провода
    // может слать именно так (например, тестируя сервер через telnet,
    // который на Windows отправляет CRLF).
    SOCKET a, b;
    CHECK(makeLoopbackPair(a, b));

    std::string raw = "hello\r\n";
    send(a, raw.c_str(), static_cast<int>(raw.size()), 0);

    std::string received;
    CHECK(protocol::recvMsg(b, received));
    CHECK(received == "hello"); // '\r' должен быть срезан, а не остаться в конце строки

    closesocket(a);
    closesocket(b);
}

TEST_CASE(protocol_send_empty_message_produces_empty_frame) {
    SOCKET a, b;
    CHECK(makeLoopbackPair(a, b));

    CHECK(protocol::sendMsg(a, ""));

    std::string received = "not empty yet";
    CHECK(protocol::recvMsg(b, received));
    CHECK(received.empty());

    closesocket(a);
    closesocket(b);
}

TEST_CASE(protocol_recv_returns_false_when_peer_closes_before_sending_newline) {
    // Обрыв соединения (или соединение, закрытое до отправки хоть чего-то) —
    // recvMsg обязан вернуть false, а не зависнуть и не бросить исключение.
    // Это ровно тот путь, из-за которого messageLoop() в Server.cpp считает
    // клиента отключившимся.
    SOCKET a, b;
    CHECK(makeLoopbackPair(a, b));

    closesocket(a); // "клиент" обрывает соединение, ничего не отправив

    std::string received;
    CHECK(!protocol::recvMsg(b, received));

    closesocket(b);
}

TEST_CASE(protocol_recv_returns_false_on_partial_message_then_disconnect) {
    // Более коварный случай: часть сообщения ушла, но '\n' так и не
    // пришёл, потому что отправитель отвалился на середине.
    SOCKET a, b;
    CHECK(makeLoopbackPair(a, b));

    std::string partial = "incomplete_no_newline";
    send(a, partial.c_str(), static_cast<int>(partial.size()), 0);
    closesocket(a);

    std::string received;
    CHECK(!protocol::recvMsg(b, received));

    closesocket(b);
}

TEST_CASE(protocol_large_message_roundtrip) {
    // Стресс-тест на цикл в sendMsg (там есть while(total < length) —
    // на большом сообщении есть реальный шанс, что один send() не
    // отправит всё за раз, и без цикла часть сообщения потерялась бы).
    SOCKET a, b;
    CHECK(makeLoopbackPair(a, b));

    std::string bigMessage(200000, 'x');
    CHECK(protocol::sendMsg(a, bigMessage));

    std::string received;
    CHECK(protocol::recvMsg(b, received));
    CHECK(received.size() == bigMessage.size());
    CHECK(received == bigMessage);

    closesocket(a);
    closesocket(b);
}
