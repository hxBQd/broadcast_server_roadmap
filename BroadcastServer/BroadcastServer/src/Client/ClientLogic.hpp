#pragma once
#include <string>
#include <chrono>

// Чистая (без I/O) логика, вынесенная из BroadcastClient::start()/inputLoop().
// Раньше это был инлайн-код внутри огромного метода start(), который в
// остальном опирается на реальную консоль (_kbhit/_getch) и реальные
// сокеты — а значит принципиально плохо тестируется как единое целое.
// Вынос именно этих кусков — единственный практичный способ покрыть
// тестами хоть что-то содержательное из Client.cpp, не пытаясь
// героически имитировать нажатия клавиш в тестах (это отдельная большая
// тема — эмуляция консольного ввода на уровне ОС, — которая не стоит
// затрат для этого проекта, см. пояснение в ClientLogicTests.cpp).
namespace client_logic {

    enum class HandshakeOutcome {
        Accepted,        // сервер подтвердил регистрацию; nickname — финальное имя
        NicknameTaken,   // сервер отклонил запрошенное имя
        UnexpectedReply  // ответ не в ожидаемом формате (fallback на requestedNickname)
    };

    struct HandshakeResult {
        HandshakeOutcome outcome;
        std::string nickname;
    };

    // Разбирает первый ответ сервера после отправки желаемого ника.
    HandshakeResult parseHandshakeReply(const std::string& reply,
        const std::string& requestedNickname);

    // Следующая задержка реконнекта по правилу экспоненциального backoff
    // с потолком (см. Config.hpp: kReconnectBackoffMultiplier, kReconnectDelayMax).
    // Тип — seconds, а не milliseconds: именно в секундах объявлены
    // kReconnectDelayInitial/kReconnectDelayMax в Config.hpp, и Client.cpp
    // хранит reconnectDelay как auto от них же — несовпадение типов тут
    // не скомпилировалось бы (chrono не разрешает неявное сужающее
    // присваивание milliseconds -> seconds).
    std::chrono::seconds nextBackoffDelay(std::chrono::seconds current);

    // Первый байт escape-последовательности расширенной клавиши (стрелки/
    // F-клавиши) в conio.h: 0x00 или 0xE0 — за ним всегда следует второй
    // байт, который нужно "съесть" и проигнорировать (см. TODO 15).
    //bool isExtendedKeyPrefix(int rawGetchResult);

    // Достаточно ли байт "печатаемый", чтобы добавить его в текущий ввод:
    // обычный ASCII (32-126) или байт кириллицы/расширенной кодовой
    // страницы (128-255). 127 (DEL) и управляющие коды 1-31 исключены.
    //bool isAcceptablePrintableChar(unsigned char c);

} // namespace client_logic

