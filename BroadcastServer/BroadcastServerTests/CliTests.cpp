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
    // Ответ на комментарий в этом тесте: раньше только проверяли, что
    // opts пуст, а факт что в stderr реально написано правильное
    // сообщение — не проверяли. Теперь перехватываем stderr так же, как
    // в питоновском проекте перехватывали через @patch("sys.stderr").
    test::CapturedStream capturedErr(std::cerr);

    char* argv[] = { (char*)"broadcast-server", (char*)"unknown_cmd" };
    int argc = 2;

    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
    CHECK(capturedErr.str().find("Error: Unknown command 'unknown_cmd'") != std::string::npos);
}

TEST_CASE(cli_empty_args_returns_nullopt) {
    test::CapturedStream capturedErr(std::cerr);

    char* argv[] = { (char*)"broadcast-server" };
    int argc = 1;

    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
    CHECK(capturedErr.str().find("Usage:") != std::string::npos);
    CHECK(capturedErr.str().find("start [--port <port>]") != std::string::npos);
    CHECK(capturedErr.str().find("connect [--host <host>] [--port <port>]") != std::string::npos);
}

// --- новые тесты: см. комментарий в Cli.cpp про "--bogus arg" ---

TEST_CASE(cli_unknown_flag_prints_warning_but_parse_still_succeeds) {
    test::CapturedStream capturedErr(std::cerr);

    char* argv[] = { (char*)"broadcast-server", (char*)"start", (char*)"--bogus" };
    int argc = 3;

    auto opts = parseArgs(argc, argv);
    // Неизвестный флаг — это предупреждение, а не фатальная ошибка:
    // остальной разбор должен пройти нормально, с дефолтами.
    CHECK(opts.has_value());
    CHECK(opts->port == 8080);
    CHECK(capturedErr.str().find("WARNING: unknown arg '--bogus'") != std::string::npos);
}

TEST_CASE(cli_port_missing_value_returns_nullopt) {
    // --port последним аргументом, без значения после него.
    test::CapturedStream capturedErr(std::cerr);

    char* argv[] = { (char*)"broadcast-server", (char*)"start", (char*)"--port" };
    int argc = 3;

    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
    CHECK(capturedErr.str().find("Error: --port requires a value") != std::string::npos);
}

TEST_CASE(cli_host_missing_value_returns_nullopt) {
    test::CapturedStream capturedErr(std::cerr);

    char* argv[] = { (char*)"broadcast-server", (char*)"connect", (char*)"--host" };
    int argc = 3;

    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
    CHECK(capturedErr.str().find("Error: --host requires a value") != std::string::npos);
}

TEST_CASE(cli_port_non_numeric_returns_nullopt) {
    // Раньше std::stoi("abc") бросал бы std::invalid_argument наружу —
    // без try/catch это уронило бы весь процесс необработанным исключением.
    test::CapturedStream capturedErr(std::cerr);

    char* argv[] = { (char*)"broadcast-server", (char*)"start", (char*)"--port", (char*)"abc" };
    int argc = 4;

    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
    CHECK(capturedErr.str().find("Error: --port value 'abc' is not a valid number") != std::string::npos);
}

TEST_CASE(cli_port_out_of_range_returns_nullopt) {
    test::CapturedStream capturedErr(std::cerr);

    char* argv[] = { (char*)"broadcast-server", (char*)"start", (char*)"--port", (char*)"999999" };
    int argc = 4;

    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
    CHECK(capturedErr.str().find("out of valid range") != std::string::npos);
}

TEST_CASE(cli_port_zero_is_out_of_range) {
    test::CapturedStream capturedErr(std::cerr);

    char* argv[] = { (char*)"broadcast-server", (char*)"start", (char*)"--port", (char*)"0" };
    int argc = 4;

    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
}

// --- валидация хоста (n.n.n.n, 0-255) ---
TEST_CASE(cli_host_valid_ip_accepted) {
    char* argv[] = { (char*)"broadcast-server", (char*)"connect", (char*)"--host", (char*)"10.0.0.1" };
    int argc = 4;
    auto opts = parseArgs(argc, argv);
    CHECK(opts.has_value());
    CHECK(opts->host == "10.0.0.1");
}

TEST_CASE(cli_host_missing_octet_returns_nullopt) {
    test::CapturedStream capturedErr(std::cerr);
    char* argv[] = { (char*)"broadcast-server", (char*)"connect", (char*)"--host", (char*)"192.168.1" };
    int argc = 4;
    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
    CHECK(capturedErr.str().find("not a valid IPv4 address") != std::string::npos);
}

TEST_CASE(cli_host_too_many_octets_returns_nullopt) {
    char* argv[] = { (char*)"broadcast-server", (char*)"connect", (char*)"--host", (char*)"1.2.3.4.5" };
    int argc = 4;
    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
}

TEST_CASE(cli_host_octet_out_of_range_returns_nullopt) {
    char* argv[] = { (char*)"broadcast-server", (char*)"connect", (char*)"--host", (char*)"300.1.1.1" };
    int argc = 4;
    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
}

TEST_CASE(cli_host_non_numeric_octet_returns_nullopt) {
    char* argv[] = { (char*)"broadcast-server", (char*)"connect", (char*)"--host", (char*)"abc.def.ghi.jkl" };
    int argc = 4;
    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
}

TEST_CASE(cli_host_leading_zero_octet_returns_nullopt) {
    // "01" — не валидная запись октета (см. комментарий в Cli.cpp про
    // неоднозначность с восьмеричной записью).
    char* argv[] = { (char*)"broadcast-server", (char*)"connect", (char*)"--host", (char*)"192.168.01.1" };
    int argc = 4;
    auto opts = parseArgs(argc, argv);
    CHECK(!opts.has_value());
}

TEST_CASE(cli_host_all_zeros_is_valid) {
    // "0" сам по себе — не "ведущий ноль" (строка длины 1), должен проходить.
    char* argv[] = { (char*)"broadcast-server", (char*)"connect", (char*)"--host", (char*)"0.0.0.0" };
    int argc = 4;
    auto opts = parseArgs(argc, argv);
    CHECK(opts.has_value());
    CHECK(opts->host == "0.0.0.0");

}

// --- закрепляем ещё два неочевидных, но реальных поведения ---

TEST_CASE(cli_duplicate_port_flag_last_one_wins) {
    // Явно не специфицировано нигде в задании — фиксируем тестом, что при
    // повторении флага побеждает последнее значение (текущее поведение
    // цикла разбора), чтобы случайный рефакторинг не изменил это тихо.
    char* argv[] = {
        (char*)"broadcast-server", (char*)"start",
        (char*)"--port", (char*)"1000",
        (char*)"--port", (char*)"2000"
    };
    int argc = 6;
    auto opts = parseArgs(argc, argv);
    CHECK(opts.has_value());
    CHECK(opts->port == 2000);
}

TEST_CASE(cli_extra_positional_argument_is_treated_as_unknown_arg) {
    // "broadcast-server start justtext" — незнакомый позиционный аргумент
    // (не начинается с "--") идёт по тому же пути, что и незнакомый флаг:
    // предупреждение, разбор не падает.
    test::CapturedStream capturedErr(std::cerr);
    char* argv[] = { (char*)"broadcast-server", (char*)"start", (char*)"justtext" };
    int argc = 3;
    auto opts = parseArgs(argc, argv);
    CHECK(opts.has_value());
    CHECK(opts->port == 8080);
    CHECK(capturedErr.str().find("WARNING: unknown arg 'justtext'") != std::string::npos);
}