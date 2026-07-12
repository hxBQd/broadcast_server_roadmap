#include <iostream>
#include <string>

void runServer(int port) {
    std::cout << "🚀 Starting broadcast server on port " << port << "...\n";
    // Здесь будет сетевой код сервера
}

void runClient(const std::string& host, int port) {
    std::cout << "🔌 Connecting to server at " << host << ":" << port << "...\n";
    // Здесь будет сетевой код клиента
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage:\n"
            << "  " << argv[0] << " start [--port <port>]\n"
            << "  " << argv[0] << " connect [--host <host>] [--port <port>]\n";
        return 1;
    }

    std::string command = argv[1];
    int default_port = 8080;
    std::string default_host = "127.0.0.1";

    // Простейший парсинг аргументов (можно расширить при желании)
    for (int i = 2; i < argc; i++) {
        if (std::string(argv[i]) == "--port" && i + 1 < argc) {
            default_port = std::stoi(argv[++i]);
        }
        else if (std::string(argv[i]) == "--host" && i + 1 < argc) {
            default_host = argv[++i];
        }
    }

    if (command == "start") {
        runServer(default_port);
    }
    else if (command == "connect") {
        runClient(default_host, default_port);
    }
    else {
        std::cerr << "Error: Unknown command '" << command << "'\n";
        return 1;
    }

    return 0;
}