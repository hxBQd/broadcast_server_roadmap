#pragma once
#include <string>
#include <mutex>
#include <functional>

class ConsoleUI {
public:
    ConsoleUI();

    // Функция запускает цикл чтения клавиатуры.
    // Вызывает onMessage, когда пользователь нажимает Enter.
    void startInputLoop(std::function<void(std::string)> onMessage);

    // Потокобезопасный вывод входящего сообщения, не ломающий текущий ввод
    void printIncomingMessage(const std::string& msg);
    void printSystemMessage(const std::string& msg);

    void stop();

private:
    void redrawInputBuffer();
    void enableVirtualTerminal(); // Для поддержки ANSI цветов и очистки строк

    std::string inputBuffer;
    std::mutex uiMutex;
    bool isRunning;
};

