#include "TestRunner.hpp"
#include "Server/Server.hpp"
#include <thread>
#include <chrono>
#include <winsock2.h>
#include <ws2tcpip.h>

// === Верхушка пирамиды тестирования ===
//
// Всё, что выше в ClientRegistryTests.cpp — быстрые изолированные unit-
// тесты (доли миллисекунды каждый, детерминированные, без сети). Здесь —
// другое: ОДИН тест, который реально поднимает BroadcastServer на
// отдельном потоке, подключается к нему настоящими TCP-сокетами через
// loopback (127.0.0.1) и проверяет, что весь стек (Server + ClientRegistry
// + Protocol) реально работает вместе. Это и есть "интеграционный тест" —
// он не заменяет unit-тесты выше (у него, в отличие от них, HORRIBLE
// debugging signal: если он падает, непонятно, какой из трёх модулей
// виноват, — только сам факт, что где-то в связке что-то не так), но
// ловит то, что unit-тесты структурно не могут поймать: реальные проблемы
// TCP-фрагментации, реальные гонки потоков, реальное поведение accept()/
// recv() операционной системы.
//
// Обрати внимание на цену интеграционного теста по сравнению с unit-тестом:
//  - на два порядка медленнее (нужен реальный sleep, чтобы сервер успел
//    забиндиться и начать слушать — это НЕ 100% надёжно, а компромисс);
//  - использует фиксированный порт — если по какой-то причине он занят
//    (например, ты параллельно тестируешь руками через тот же порт),
//    тест сломается не из-за бага, а из-за окружения.
// Именно поэтому таких тестов в реальных проектах МАЛО — они дорогие.
// Достаточно нескольких на самые важные сквозные сценарии, а не по одному
// на каждое правило (для правил есть unit-тесты выше, они дешевле на порядки).

namespace {

    SOCKET connectRealClient(int port) {
        SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<u_short>(port));
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
            closesocket(s);
            return INVALID_SOCKET;
        }
        return s;
    }

    // Тот же message framing, что и в Network/Protocol.cpp — здесь
    // продублирован намеренно: это тест снаружи системы, с точки зрения
    // "клиента", который ничего не знает о внутренней реализации сервера,
    // кроме публичного сетевого протокола (строка + '\n').
    bool recvLine(SOCKET s, std::string& out) {
        out.clear();
        char c;
        while (true) {
            int r = recv(s, &c, 1, 0);
            if (r <= 0) return false;
            if (c == '\n') break;
            if (c != '\r') out += c;
        }
        return true;
    }

    void sendLine(SOCKET s, const std::string& msg) {
        std::string packet = msg + "\n";
        send(s, packet.c_str(), static_cast<int>(packet.size()), 0);
    }

} // namespace

//[RUN] integration_two_real_clients_exchange_broadcast_over_loopback
//[2026 - 07 - 23 08:20 : 38][INFO] 🚀 Broadcast server is listening on port 55231...
//Press Ctrl + C to shutdown gracefully.
//[2026 - 07 - 23 08:20 : 39][CONNECT][Socket 240] New socket connected.Waiting for handshake...
//[2026 - 07 - 23 08:20 : 39][CONNECT][Socket 292] New socket connected.Waiting for handshake...
//[2026 - 07 - 23 08:20 : 39][INFO][Socket 240] Alice joined.
//[2026 - 07 - 23 08:20 : 39][INFO][Socket 292] Bob joined.
//CHECK failed : [2026 - 07 - 23 08:20 : 39] [MESSAGE] [Socket 240] Client[Alice] : hello from alice
//received.find("hello from alice") != std::string::npos(D : \shared\backend\broadcast_server_cli\broadcast_server_roadmap\BroadcastServer\BroadcastServerTests\ServerIntegrationTests.cpp:110)
//[2026 - 07 - 23 08:20 : 39][DISCONNECT][Socket 240] Alice disconnected.
//[2026 - 07 - 23 08:20 : 39][DISCONNECT][Socket 292] Bob connection closed(server shutdown).
//[2026 - 07 - 23 08:20 : 39][INFO] 👋 Server shut down gracefully.
//[FAIL] integration_two_real_clients_exchange_broadcast_over_loopback
// этот тест упал с впн на хосте и я хочу знать почему нормальным языком, 
// имею ввиду чтобы разжевал все тонкости, а то для меня это всё тёмный лес
// дело в том что в остальные разы с впн он продержался. Как это работает?
TEST_CASE(integration_two_real_clients_exchange_broadcast_over_loopback) {
    constexpr int kTestPort = 55231; // отдельный порт, чтобы не пересекаться с реальным запуском

    BroadcastServer server(kTestPort);
    std::thread serverThread([&server]() { server.start(); });

    // Даём серверу время забиндиться и войти в accept()-цикл. Это тот
    // самый компромисс, из-за которого интеграционные тесты не такие
    // надёжные, как unit — см. комментарий в начале файла.
    std::this_thread::sleep_for(std::chrono::milliseconds(300));

    SOCKET clientA = connectRealClient(kTestPort);
    CHECK(clientA != INVALID_SOCKET);
    if (clientA == INVALID_SOCKET) { server.stop(); serverThread.join(); return; }

    sendLine(clientA, "Alice");
    std::string ackA;
    CHECK(recvLine(clientA, ackA));
    CHECK(ackA.rfind("NICK:", 0) == 0);

    SOCKET clientB = connectRealClient(kTestPort);
    CHECK(clientB != INVALID_SOCKET);
    if (clientB == INVALID_SOCKET) { closesocket(clientA); server.stop(); serverThread.join(); return; }

    sendLine(clientB, "Bob");
    std::string ackB;
    CHECK(recvLine(clientB, ackB));

    // Alice должна увидеть системное сообщение о присоединении Bob —
    // это реальный broadcast от реального Server через реальный ClientRegistry.
    std::string joinMsg;
    CHECK(recvLine(clientA, joinMsg));
    CHECK(joinMsg.find("Bob joined the chat") != std::string::npos);

    // Alice шлёт сообщение — Bob должен получить его через настоящий TCP.
    sendLine(clientA, "hello from alice");
    std::string received;
    CHECK(recvLine(clientB, received));
    CHECK(received.find("Alice") != std::string::npos);
    CHECK(received.find("hello from alice") != std::string::npos);

    closesocket(clientA);
    closesocket(clientB);
    server.stop();
    serverThread.join();
}
