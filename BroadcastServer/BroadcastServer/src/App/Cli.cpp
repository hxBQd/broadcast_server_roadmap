#include "App/Cli.hpp"
#include <iostream>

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
        if (arg == "--port" && i + 1 < argc) {
            options.port = std::stoi(argv[++i]);
        }
        else if (arg == "--host" && i + 1 < argc) {
            options.host = argv[++i];
        }
    }

    return options;
}
