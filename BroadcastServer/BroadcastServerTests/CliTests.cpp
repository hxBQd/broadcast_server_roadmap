#include "TestRunner.hpp"
#include "App/Cli.hpp"
#include <vector>
#include <string>

TEST_CASE(cli_start_default_options) {
    char* argv[] = { (char*)"broadcast-server", (char*)"start" };
    int argc = 2;

    auto opts = parseArgs(argc, argv);
    CHECK(opts.has_value());
    CHECK(opts->command == Command::Start);
    CHECK(opts->port == 8080);
    CHECK(opts->host == "127.0.0.1");
}

TEST_CASE(cli_start_custom_port) {
    char* argv[] = { (char*)"broadcast-server", (char*)"start", (char*)"--port", (char*)"9090" };
    int argc = 4;

    auto opts = parseArgs(argc, argv);
    CHECK(opts.has_value());
    CHECK(opts->command == Command::Start);
    CHECK(opts->port == 9090);
}

TEST_CASE(cli_connect_default_options) {
    char* argv[] = { (char*)"broadcast-server", (char*)"connect" };
    int argc = 2;

    auto opts = parseArgs(argc, argv);
    CHECK(opts.has_value());
    CHECK(opts->command == Command::Connect);
    CHECK(opts->host == "127.0.0.1");
    CHECK(opts->port == 8080);
}

TEST_CASE(cli_connect_custom_host_and_port) {
    char* argv[] = {
        (char*)"broadcast-server",
        (char*)"connect",
        (char*)"--host",
        (char*)"192.168.1.50",
        (char*)"--port",
        (char*)"3000"
    };
    int argc = 6;

    auto opts = parseArgs(argc, argv);
    CHECK(opts.has_value());
    CHECK(opts->command == Command::Connect);
    CHECK(opts->host == "192.168.1.50");
    CHECK(opts->port == 3000);
}

TEST_CASE(cli_unknown_command_returns_nullopt) {
    char* argv[] = { (char*)"broadcast-server", (char*)"unknown_cmd" };
    int argc = 2;

    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
    // в python проекте отлавливался std::cerr (ну или он там как-то по другому назывался)
    // через декоратор там поток stderr отлавливал и проверил бы что там именно написано 
    // Error: Unknown command 'unknown_cmd'
}

TEST_CASE(cli_empty_args_returns_nullopt) {
    char* argv[] = { (char*)"broadcast-server" };
    int argc = 1;

    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
    // тут та же херня - отловил stderr на наличие
    //"Usage:
    //D:\shared\backend\broadcast_server_cli\broadcast_server_roadmap\BroadcastServer\x64\Debug\BroadcastServer.exe start[--port <port>]
    //D:\shared\backend\broadcast_server_cli\broadcast_server_roadmap\BroadcastServer\x64\Debug\BroadcastServer.exe connect[--host <host>][--port <port>]"
    // ну или что похожее
}

// смотри Cli.cpp для доп теста