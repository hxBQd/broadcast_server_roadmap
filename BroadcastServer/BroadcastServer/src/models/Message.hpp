//#pragma once
//
//#include <string>
//
//// Структура для хранения отправляемого/получаемого сообщения
//struct Message {
//    std::string sender;    // Кто отправил (никнейм или "SERVER")
//    std::string text;      // Текст сообщения
//    std::string timestamp; // Время отправки (в виде строки для простоты вывода)
//
//    Message(const std::string& s, const std::string& t, const std::string& time = "")
//        : sender(s), text(t), timestamp(time) {}
//};
//

#pragma once
#include <string>

// Типы сообщений для внутреннего роутинга (поможет с TODO 5 - уведомление об отключении)
enum class MessageType {
    TEXT,
    SYSTEM_JOIN,
    SYSTEM_LEAVE,
    SERVER_SHUTDOWN
};

struct Message {
    MessageType type;
    std::string author;
    std::string text;
    std::string timestamp;
};