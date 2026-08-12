#include "App/Cli.hpp"
#include <iostream>
#include <vector>

namespace {
    // Проверяет формат n.n.n.n, n in [0, 255], без ведущих нулей (01 — не
    // валидный октет, это защищает от неоднозначности с восьмеричной
    // записью и просто нестандартная запись IPv4).
    //
    // Не публичная функция — Cli.hpp её не объявляет: это деталь
    // реализации parseArgs, а не часть внешнего API модуля. Тестируется
    // косвенно через parseArgs (так же, как остальные ветки разбора),
    // а не напрямую — так же тестируется вся остальная логика в этом файле.
    //
    // Важно: Client.cpp дальше скармливает host в inet_pton(AF_INET, ...),
    // которая понимает ТОЛЬКО числовой IPv4 (не резолвит "localhost" и
    // доменные имена) — так что эта проверка не придумана с потолка, она
    // отражает реальное ограничение того, что произойдёт дальше в рантайме.
    bool isValidIPv4(const std::string& host) {
        std::vector<std::string> octets;
        size_t start = 0;
        while (true) {
            size_t dot = host.find('.', start);
            if (dot == std::string::npos) {
                octets.push_back(host.substr(start));
                break;
            }
            octets.push_back(host.substr(start, dot - start));
            start = dot + 1;
        }
        if (octets.size() != 4) {
            return false;
        }
        for (const auto& octet : octets) {
            if (octet.empty() || octet.size() > 3) {
                return false;
            }
            for (char c : octet) {
                if (c < '0' || c > '9') {
                    return false;
                }
            }
            if (octet.size() > 1 && octet[0] == '0') {
                return false; // "01" и т.п. — не валидная запись
            }
            if (std::stoi(octet) > 255) {
                return false;
            }
        }
        return true;
    }
} // namespace



void printUsage(const char* programName) {
    std::cerr << "Usage:\n"
        << "  " << programName << " start [--port <port>]\n"
        << "  " << programName << " connect [--host <host>] [--port <port>]\n";
}

std::optional<CliOptions> parseArgs(int argc, char* argv[]) {
    if (argc < 2) {
        printUsage(argv[0]);
        return std::nullopt;
    }

    std::string commandStr = argv[1];

    CliOptions options;
    if (commandStr == "start") {
        options.command = Command::Start;
    }
    else if (commandStr == "connect") {
        options.command = Command::Connect;
    }
    else {
        std::cerr << "Error: Unknown command '" << commandStr << "'\n";
        return std::nullopt;
    }

    for (int i = 2; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--port") {
            // Известный флаг, но без значения после него — это не то же самое,
            // что неизвестный флаг. Молчаливо падать в "unknown arg" здесь
            // неправильно: пользователь написал флаг верно, просто забыл
            // значение — сообщение об ошибке должно указывать именно на это.
            if (i + 1 >= argc) {
                std::cerr << "Error: --port requires a value\n";
                return std::nullopt;
            }

            std::string value = argv[++i];
            try {
                options.port = std::stoi(value);
            }
            catch (const std::exception&) {
                // std::stoi бросает std::invalid_argument/std::out_of_range —
                // без try/catch это уронило бы всю программу необработанным
                // исключением на "--port abc". Ловим и превращаем в понятную
                // пользователю ошибку разбора аргументов.
                std::cerr << "Error: --port value '" << value << "' is not a valid number\n";
                return std::nullopt;
            }
        }
        else if ((arg == "--host") && (options.command == Command::Connect)) {
            if (i + 1 >= argc) {
                std::cerr << "Error: --host requires a value\n";
                return std::nullopt;
            }
            options.host = argv[++i];
        }
        else {
            // Ответ на комментарий в коде: неизвестный флаг — это не
            // фатальная ошибка (в отличие от --port/--host без значения),
            // поэтому только предупреждение, разбор продолжается с
            // дефолтами для всего остального.
            std::cerr << "WARNING: unknown arg '" << arg << "'\n";
        }
    }

    if (options.port < 1 || options.port > 65535) {
        std::cerr << "Error: --port value " << options.port << " is out of valid range (1-65535)\n";
        return std::nullopt;
    }

    // проверка валидности хоста
    if ((options.command == Command::Connect) && (!isValidIPv4(options.host))) {
        std::cerr << "Error: --host value '" << options.host
            << "' is not a valid IPv4 address (expected n.n.n.n, each n in [0,255])\n";
        return std::nullopt;
    }

    return options;
}
