#pragma once
#include <string>
#include <optional>

struct AppConfig {
    std::string mode; // "start" или "connect"
    int port = 8080;
    std::string host = "127.0.0.1";
};

class AppCLI {
public:
    static std::optional<AppConfig> parseArgs(int argc, char* argv[]);
    static void printHelp();
};

