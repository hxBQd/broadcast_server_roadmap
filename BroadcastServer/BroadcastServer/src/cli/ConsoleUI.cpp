#include "ConsoleUI.hpp"
#include <iostream>
#include <conio.h>
#include <windows.h>

ConsoleUI::ConsoleUI() : isRunning(false) {
    enableVirtualTerminal();
}

void ConsoleUI::enableVirtualTerminal() {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD dwMode = 0;
    GetConsoleMode(hOut, &dwMode);
    dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    SetConsoleMode(hOut, dwMode);
}

void ConsoleUI::startInputLoop(std::function<void(std::string)> onMessage) {
    isRunning = true;
    inputBuffer.clear();

    {
        std::lock_guard<std::mutex> lock(uiMutex);
        redrawInputBuffer();
    }

    while (isRunning) {
        if (_kbhit()) { // Если клавиша нажата
            int ch = _getch();

            std::lock_guard<std::mutex> lock(uiMutex);

            if (ch == '\r') { // Enter
                std::string msgToSend = inputBuffer;
                inputBuffer.clear();

                // Печатаем наше сообщение так же, как входящее, для красоты лога
                std::cout << "\r\033[2K> " << msgToSend << "\n";
                redrawInputBuffer();

                if (!msgToSend.empty() && onMessage) {
                    onMessage(msgToSend);
                }
            }
            else if (ch == '\b' || ch == 8) { // Backspace
                if (!inputBuffer.empty()) {
                    inputBuffer.pop_back();
                    redrawInputBuffer();
                }
            }
            else if (ch >= 32 && ch <= 126) { // Печатаемые символы
                inputBuffer += static_cast<char>(ch);
                std::cout << static_cast<char>(ch);
            }
        }
        Sleep(10); // Чтобы не грузить процессор на 100%
    }
}

void ConsoleUI::printIncomingMessage(const std::string& msg) {
    std::lock_guard<std::mutex> lock(uiMutex);
    // \r возвращает каретку в начало, \033[2K очищает всю строку
    std::cout << "\r\033[2K" << msg << "\n";
    redrawInputBuffer();
}

void ConsoleUI::printSystemMessage(const std::string& msg) {
    std::lock_guard<std::mutex> lock(uiMutex);
    std::cout << "\r\033[2K" << "\033[93m" << msg << "\033[0m\n"; // Желтый цвет для системных логов
    redrawInputBuffer();
}

void ConsoleUI::redrawInputBuffer() {
    std::cout << "\r\033[2K> " << inputBuffer;
}

void ConsoleUI::stop() {
    isRunning = false;
}

