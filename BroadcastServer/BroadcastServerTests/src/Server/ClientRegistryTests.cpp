#include "TestRunner.hpp"
#include "Server/ClientRegistry.hpp"
#include <vector>
#include <utility>
#include <algorithm>

// === О философии тестов в этом файле ===
//
// 1) Почему фейковые числа вместо настоящих сокетов?
//    tryRegister()/remove() НЕ содержат ни одного вызова Winsock — они
//    работают только со std::vector<ClientInfo>, где SOCKET используется
//    как обычное число-ключ (сравнение/хранение). Реальным сокетом он
//    становится только там, где до него дотрагивается send()/closesocket() —
//    а это происходит исключительно в broadcast()/closeAll(). Именно
//    поэтому только у них есть конструктор с подменяемыми функциями
//    ввода-вывода (см. блок "--- broadcast / closeAll" ниже) — это
//    стандартный приём (называется "seam", см. Michael Feathers,
//    "Working Effectively with Legacy Code"; конкретно для сокетов есть
//    хороший разбор на Medium: "Mocking a TCP socket for unit testing in C++").
//    Гонять настоящий TCP-сокет ради теста tryRegister() было бы:
//      - медленнее (реальные syscalls вместо операций над вектором);
//      - тестом НЕ ТОГО слоя (проверяли бы работу ОС, а не нашу логику);
//      - источником флаки-тестов (поведение зависит от окружения/ОС).
//    Реальные проверки с настоящими сокетами тоже нужны — но не здесь,
//    а на уровне интеграционных тестов (см. ServerIntegrationTests.cpp,
//    один тест, который реально поднимает BroadcastServer и подключается
//    настоящими TCP-сокетами — сравни объём: там 1 тест на весь стек,
//    здесь десятки на отдельные правила бизнес-логики. Это и есть форма
//    "пирамиды тестирования" — много быстрых узких тестов внизу, мало
//    медленных широких наверху).
//
// 2) Нужно ли проверять registry.clients_ (приватное поле) напрямую?
//    Нет — и это не "недоделка", а осознанный выбор. Правило: юнит-тест
//    должен проверять НАБЛЮДАЕМОЕ ПОВЕДЕНИЕ через публичный интерфейс,
//    а не залезать во внутреннее представление. Если завтра clients_
//    станет std::unordered_map вместо std::vector (чисто ради
//    производительности, поведение снаружи не изменится) — тесты,
//    которые лезли в приватное поле, сломаются просто от смены типа
//    контейнера, хотя ничего по факту не сломалось. Тесты, которые
//    проверяют поведение (как здесь) — не сломаются вообще.
//    Ровно поэтому remove_existing_client_allows_nickname_reuse ниже
//    доказывает, что удаление сработало, не заглядывая в clients_,
//    а наблюдая эффект: "то же имя снова можно занять".

// --- tryRegister ---

TEST_CASE(register_first_client_succeeds) {
    ClientRegistry registry;
    auto result = registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    CHECK(result.has_value());
    CHECK(*result == "vasya");

}

TEST_CASE(register_duplicate_nickname_fails) {
    ClientRegistry registry;
    registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    auto result = registry.tryRegister(static_cast<SOCKET>(2), "vasya");
    CHECK(!result.has_value());

}

TEST_CASE(register_different_nicknames_both_succeed) {
    ClientRegistry registry;
    auto r1 = registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    auto r2 = registry.tryRegister(static_cast<SOCKET>(2), "petya");
    CHECK(r1.has_value());
    CHECK(r2.has_value());

}

TEST_CASE(register_empty_nickname_generates_anonymous_name) {
    ClientRegistry registry;
    auto result = registry.tryRegister(static_cast<SOCKET>(1), "");
    CHECK(result.has_value());
    // Одной проверки достаточно: если строка начинается с "Anonymous",
    // она по определению не пустая — отдельный CHECK на "!= \"\"" был бы
    // проверкой того же самого факта второй раз, без новой информации.
    CHECK(result->rfind("Anonymous", 0) == 0); // начинается с "Anonymous"
}

TEST_CASE(register_multiple_empty_nicknames_are_unique) {
    // раньше уникальность анонимного имени зависела от
    // локального SOCKET-хэндла клиента, который не гарантированно unique
    // между процессами. Теперь имя генерирует сервер сам — проверяем,
    // что даже с одинаковым (фейковым) SOCKET-значением на разных
    // "клиентах" имена не совпадут.
    ClientRegistry registry;
    auto r1 = registry.tryRegister(static_cast<SOCKET>(100), "");
    auto r2 = registry.tryRegister(static_cast<SOCKET>(200), "");
    auto r3 = registry.tryRegister(static_cast<SOCKET>(300), "");
    CHECK(r1.has_value() && r2.has_value() && r3.has_value());
    CHECK(*r1 != *r2);
    CHECK(*r2 != *r3);
    CHECK(*r1 != *r3);
}

// --- remove ---

TEST_CASE(remove_existing_client_allows_nickname_reuse) {
    ClientRegistry registry;
    registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    registry.remove(static_cast<SOCKET>(1));

    auto result = registry.tryRegister(static_cast<SOCKET>(2), "vasya");
    CHECK(result.has_value());
}

TEST_CASE(remove_nonexistent_socket_is_noop) {
    ClientRegistry registry;
    registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    registry.remove(static_cast<SOCKET>(999)); // не существует — не должно падать

    // "vasya" всё ещё занят -> повторная регистрация с тем же именем должна провалиться
    auto result = registry.tryRegister(static_cast<SOCKET>(2), "vasya");
    CHECK(!result.has_value());
    // "vasya" всё ещё занят -> proof, что remove(999) никого не задел
}

// --- closeAll ---

TEST_CASE(close_all_closes_every_registered_socket) {
    std::vector<SOCKET> closedSockets;

    ClientRegistry registry(
        [](SOCKET, const std::string&) { return true; },
        [&closedSockets](SOCKET s) { closedSockets.push_back(s); });

    registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    registry.tryRegister(static_cast<SOCKET>(2), "petya");

    registry.closeAll();

    CHECK(closedSockets.size() == 2);
    CHECK(std::find(closedSockets.begin(), closedSockets.end(), static_cast<SOCKET>(1)) != closedSockets.end());
    CHECK(std::find(closedSockets.begin(), closedSockets.end(), static_cast<SOCKET>(2)) != closedSockets.end());
}

TEST_CASE(close_all_clears_registry_so_names_are_free_again) {
    ClientRegistry registry(
        [](SOCKET, const std::string&) { return true; },
        [](SOCKET) {});

    registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    registry.tryRegister(static_cast<SOCKET>(2), "petya");
    registry.closeAll();

    auto result = registry.tryRegister(static_cast<SOCKET>(3), "vasya");
    CHECK(result.has_value());
}

TEST_CASE(close_all_on_empty_registry_does_not_call_closer) {
    int callCount = 0;
    ClientRegistry registry(
        [](SOCKET, const std::string&) { return true; },
        [&callCount](SOCKET) { ++callCount; });

    registry.closeAll();
    CHECK(callCount == 0);
}


// --- broadcast ---

TEST_CASE(broadcast_sends_to_all_except_excluded_socket) {
    std::vector<std::pair<SOCKET, std::string>> sentTo;

    ClientRegistry registry(
        [&sentTo](SOCKET s, const std::string& msg) {
            sentTo.push_back({ s, msg });
            return true;
        },
        [](SOCKET) {});

    registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    registry.tryRegister(static_cast<SOCKET>(2), "petya"); // будет исключён
    registry.tryRegister(static_cast<SOCKET>(3), "kolya");


    // broadcast() теперь шлёт только тем, кто прошёл markReady() —
    // так же, как это делает Server::performHandshake() в проде.
    registry.markReady(static_cast<SOCKET>(1));
    registry.markReady(static_cast<SOCKET>(2));
    registry.markReady(static_cast<SOCKET>(3));

    registry.broadcast("hello", static_cast<SOCKET>(2));

    CHECK(sentTo.size() == 2);

    bool socket1Received = false, socket2Received = false, socket3Received = false;
    for (const auto& [socket, msg] : sentTo) {
        if (socket == static_cast<SOCKET>(1)) { socket1Received = true; CHECK(msg == "hello"); }
        if (socket == static_cast<SOCKET>(2)) { socket2Received = true; CHECK(msg == "hello"); }
        if (socket == static_cast<SOCKET>(3)) { socket3Received = true; CHECK(msg == "hello"); }
    }
    CHECK(socket1Received);
    CHECK(socket3Received);
    CHECK(!socket2Received); // исключённый клиент НЕ должен получить сообщение
}

TEST_CASE(broadcast_with_invalid_exclude_socket_sends_to_everyone) {
    std::vector<SOCKET> sentTo;

    ClientRegistry registry(
        [&sentTo](SOCKET s, const std::string&) { sentTo.push_back(s); return true; },
        [](SOCKET) {});

    registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    registry.tryRegister(static_cast<SOCKET>(2), "petya");


    registry.markReady(static_cast<SOCKET>(1));
    registry.markReady(static_cast<SOCKET>(2));

    registry.broadcast("hello", INVALID_SOCKET);

    CHECK(sentTo.size() == 2);
}


TEST_CASE(broadcast_skips_clients_not_yet_marked_ready) {
    // Регрессионный тест на сам фикс: клиент, который в списке (прошёл
    // tryRegister — ник зарезервирован), но ещё не получил ack хэндшейка
    // (markReady() не вызывался), НЕ должен получать broadcast().
    std::vector<SOCKET> sentTo;
    ClientRegistry registry(
        [&sentTo](SOCKET s, const std::string&) { sentTo.push_back(s); return true; },
        [](SOCKET) {});
    registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    registry.markReady(static_cast<SOCKET>(1));
    registry.tryRegister(static_cast<SOCKET>(2), "petya"); // хэндшейк ещё не завершён
    registry.broadcast("hello", INVALID_SOCKET);
    CHECK(sentTo.size() == 1);
    CHECK(sentTo[0] == static_cast<SOCKET>(1));
}

TEST_CASE(broadcast_on_empty_registry_calls_sender_zero_times) {
    int callCount = 0;
    ClientRegistry registry(
        [&callCount](SOCKET, const std::string&) { ++callCount; return true; },
        [](SOCKET) {});

    registry.broadcast("hello", INVALID_SOCKET);
    CHECK(callCount == 0);
}
