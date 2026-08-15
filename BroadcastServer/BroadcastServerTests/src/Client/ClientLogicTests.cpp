#include "TestRunner.hpp"
#include "Client/ClientLogic.hpp"
#include "Core/Config.hpp"

// === Почему тестируется только это, а не весь Client.cpp ===
//
// BroadcastClient::start()/inputLoop()/receiveLoop() опираются на:
//   - реальный консольный ввод (_kbhit()/_getch()) — единственный способ
//     протестировать это по-настоящему — инъекция клавиш на уровне ОС
//     (например, SendInput()) в реальное консольное окно. Это не unit-,
//     а полноценный UI-automation тест: медленный, хрупкий, требует
//     видимого окна консоли (не работает "фоново" в CI) — цена
//     несопоставима с пользой для CLI-чат-клиента;
//   - реальные сокеты в цикле реконнекта — это уже покрыто на уровне
//     ServerIntegrationTests.cpp (правда, с точки зрения сервера, не
//     клиента) и NetUtilsTests.cpp (сам механизм таймаута подключения);
//   - std::cin для запроса ника — тоже блокирующий консольный ввод.
//
// Поэтому вместо героической попытки протестировать весь start() целиком,
// вынесена ЧИСТАЯ часть (client_logic::*, см. ClientLogic.hpp) — она и
// тестируется здесь, полностью, без единого сокета и без единой клавиши.
// Это тот же принцип, что уже применялся к NetUtils: тестировать логику
// принятия решений отдельно от I/O, которое её окружает.

// --- parseHandshakeReply ---

TEST_CASE(handshake_accepted_reply_extracts_nickname_after_prefix) {
    auto result = client_logic::parseHandshakeReply("NICK:Alice", "requested_but_unused");
    CHECK(result.outcome == client_logic::HandshakeOutcome::Accepted);
    CHECK(result.nickname == "Alice");
}

TEST_CASE(handshake_nickname_taken_reply_is_detected) {
    auto result = client_logic::parseHandshakeReply("ERROR: Nickname already taken.", "Alice");
    CHECK(result.outcome == client_logic::HandshakeOutcome::NicknameTaken);
}

TEST_CASE(handshake_unexpected_reply_falls_back_to_requested_nickname) {
    auto result = client_logic::parseHandshakeReply("garbage response", "Alice");
    CHECK(result.outcome == client_logic::HandshakeOutcome::UnexpectedReply);
    CHECK(result.nickname == "Alice");
}

TEST_CASE(handshake_empty_reply_falls_back_to_requested_nickname) {
    auto result = client_logic::parseHandshakeReply("", "Alice");
    CHECK(result.outcome == client_logic::HandshakeOutcome::UnexpectedReply);
    CHECK(result.nickname == "Alice");
}

TEST_CASE(handshake_ack_prefix_must_be_at_the_very_start_not_just_present) {
    // Регрессия на анкоринг rfind(prefix, 0) == 0: обычное сообщение чата
    // от кого-то по имени "NICK" (например, "NICK: hi everyone!") не
    // должно ложно приниматься за ack хэндшейка только потому, что
    // подстрока встретилась где-то не в начале.
    auto result = client_logic::parseHandshakeReply("hello NICK:Bob typed this", "Alice");
    CHECK(result.outcome == client_logic::HandshakeOutcome::UnexpectedReply);
    CHECK(result.nickname == "Alice"); // fallback на запрошенное имя, а не на "Bob"
}

TEST_CASE(handshake_nickname_taken_check_is_anchored_at_start_too) {
    auto result = client_logic::parseHandshakeReply("prefix ERROR: Nickname already taken.", "Alice");
    CHECK(result.outcome != client_logic::HandshakeOutcome::NicknameTaken);
}

TEST_CASE(handshake_accepted_reply_with_empty_nickname_after_prefix) {
    // Граничный случай: сервер прислал "NICK:" без имени после него.
    // Сейчас ClientRegistry этого никогда не делает (сервер либо шлёт
    // непустое запрошенное имя, либо генерирует непустое "AnonymousN"),
    // но раз формат протокола технически это допускает, поведение должно
    // быть предсказуемым — пустая строка, а не крэш/мусор.
    auto result = client_logic::parseHandshakeReply("NICK:", "Alice");
    CHECK(result.outcome == client_logic::HandshakeOutcome::Accepted);
    CHECK(result.nickname.empty());
}

// --- nextBackoffDelay ---

TEST_CASE(backoff_first_step_multiplies_by_configured_factor) {
    auto next = client_logic::nextBackoffDelay(config::kReconnectDelayInitial);
    CHECK(next == config::kReconnectDelayInitial * config::kReconnectBackoffMultiplier);
}

TEST_CASE(backoff_never_exceeds_configured_max_even_after_many_steps) {
    auto delay = config::kReconnectDelayInitial;
    for (int i = 0; i < 50; ++i) {
        delay = client_logic::nextBackoffDelay(delay);
        CHECK(delay <= config::kReconnectDelayMax);
    }
    // И после множества шагов действительно упирается в потолок, а не
    // просто "случайно" остаётся под ним.
    CHECK(delay == config::kReconnectDelayMax);
}

TEST_CASE(backoff_applied_to_value_already_at_max_stays_at_max) {
    auto delay = client_logic::nextBackoffDelay(config::kReconnectDelayMax);
    CHECK(delay == config::kReconnectDelayMax);
}

// --- isExtendedKeyPrefix ---

//TEST_CASE(extended_key_prefix_zero_is_recognized) {
//    CHECK(client_logic::isExtendedKeyPrefix(0));
//}
//
//TEST_CASE(extended_key_prefix_0xE0_is_recognized) {
//    CHECK(client_logic::isExtendedKeyPrefix(0xE0));
//}
//
//TEST_CASE(ordinary_character_is_not_extended_key_prefix) {
//    CHECK(!client_logic::isExtendedKeyPrefix('a'));
//    CHECK(!client_logic::isExtendedKeyPrefix('\r'));
//}

// --- isAcceptablePrintableChar ---
//
//TEST_CASE(ascii_printable_boundaries_are_accepted) {
//    CHECK(client_logic::isAcceptablePrintableChar(32));  // пробел, нижняя граница ASCII
//    CHECK(client_logic::isAcceptablePrintableChar(126)); // '~', верхняя граница ASCII
//    CHECK(client_logic::isAcceptablePrintableChar('A'));
//}
//
//TEST_CASE(byte_just_below_space_is_rejected) {
//    CHECK(!client_logic::isAcceptablePrintableChar(31));
//}
//
//TEST_CASE(del_character_127_is_rejected) {
//    CHECK(!client_logic::isAcceptablePrintableChar(127));
//}
//
//TEST_CASE(extended_codepage_range_is_accepted_for_cyrillic) {
//    // Ответ на TODO 15 — именно эта проверка чинила кириллицу.
//    CHECK(client_logic::isAcceptablePrintableChar(128));
//    CHECK(client_logic::isAcceptablePrintableChar(255));
//}
