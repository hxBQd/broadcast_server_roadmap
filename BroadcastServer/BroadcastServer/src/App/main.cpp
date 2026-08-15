#include "App/Cli.hpp"
#include "Server/Server.hpp"
#include "Client/Client.hpp"
#include "Network/WinsockGuard.hpp"
#include "Core/Logger.hpp"
#include <iostream>
#include <windows.h>


int main(int argc, char* argv[]) {
    //SetConsoleCP(CP_UTF8);  // надо ли?
    //SetConsoleOutputCP(CP_UTF8);

    auto options = parseArgs(argc, argv);
    if (!options) {
        return 1;
    }

    WinsockGuard winsock;
    if (!winsock.isOk()) {
        std::cerr << "\xE2\x9D\x8C WSAStartup failed.\n";
        return 1;
    }

    if (options->command == Command::Start) {
        BroadcastServer server(options->port);
        server.start();
    }
    else {
        BroadcastClient client(options->host, options->port);
        client.start();
    }

    Logger::Shutdown(); // ?

    return 0;
}