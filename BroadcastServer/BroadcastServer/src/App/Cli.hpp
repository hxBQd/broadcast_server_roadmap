#pragma once
#include <string>
#include <optional>

// Аналог cli.py: всё, что касается разбора argv и usage-сообщений,
// живёт здесь — main.cpp остаётся тонкой точкой входа (ответ ‹1›).
enum class Command {
    Start,
    Connect
};

struct CliOptions {
    Command command;
    int port = 8080;
    std::string host = "127.0.0.1";
};

// Возвращает std::nullopt и печатает usage/ошибку в stderr,
// если argv некорректны или команда неизвестна.
std::optional<CliOptions> parseArgs(int argc, char* argv[]);

void printUsage(const char* programName);
