#include "AppCLI.hpp"
#include <iostream>

std::optional<AppConfig> AppCLI::parseArgs(int argc, char* argv[]) {
    if (argc < 2) {
        return std::nullopt;
    }

    AppConfig config;
    config.mode = argv[1];

    if (config.mode != "start" && config.mode != "connect") {
        return std::nullopt;
    }

    for (int i = 2; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            config.port = std::stoi(argv[++i]);
        }
        else if (arg == "--host" && i + 1 < argc) {
            config.host = argv[++i];
        }
    }
    return config;
}

void AppCLI::printHelp() {
    std::cout << "Usage:\n"
        << "  Server: BroadcastServer.exe start [--port PORT]\n"
        << "  Client: BroadcastServer.exe connect [--host IP] [--port PORT]\n";
}

