#pragma once
#include <string>

// Общий "словарь" протокола хэндшейка между Server и Client — раньше
// строки "ERROR: Nickname already taken." дублировались как магический
// литерал в обоих файлах. Теперь оба смотрят в одно место.
namespace handshake {

    // Сервер отправляет это + финальное имя клиента сразу после успешной
    // регистрации (имя может отличаться от запрошенного, если клиент
    // прислал пустую строку — см. TODO 11, автогенерация анонимного имени).
    inline const char* kNicknameAckPrefix = "NICK:";

    inline const char* kNicknameTakenError = "ERROR: Nickname already taken.";

} // namespace handshake