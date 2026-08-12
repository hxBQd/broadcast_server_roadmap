#include "TestRunner.hpp"
#include "Core/PathUtils.hpp"
#include <filesystem>

// === Почему тут нет "фейкового GetModuleFileNameW" ===
//
// В ClientRegistry был смысл подменять I/O (send/closesocket), потому что
// от результата подмены зависело несколько разных, содержательных
// поведений (кто получил сообщение, какие сокеты закрылись). Здесь же
// единственная ветка, которую нельзя проверить напрямую — это fallback
// на "." при ошибке GetModuleFileNameW (см. PathUtils.cpp), а это ОДНА
// тривиальная строка кода ("если len == 0, вернуть '.'"). Городить seam
// (function pointer/std::function на WinAPI-вызов) ради проверки одной
// строки — цена ceremony превышает пользу. Вместо этого тестируем то,
// что реально происходит в нормальном режиме работы — благо тестовый
// .exe сам по себе является отличным "живым" случаем: у него точно есть
// реальный путь на диске, который можно проверить независимо через
// std::filesystem, не переизобретая внутри теста те же WinAPI-вызовы.

TEST_CASE(get_executable_dir_returns_non_empty_path) {
    std::string dir = paths::getExecutableDir();
    CHECK(!dir.empty());
}

TEST_CASE(get_executable_dir_ends_with_trailing_separator) {
    // Контракт из комментария в PathUtils.hpp: "с завершающим '\'" —
    // важно для потребителей (Server.cpp/Client.cpp просто конкатенируют
    // dir + filename без добавления разделителя самостоятельно).
    std::string dir = paths::getExecutableDir();
    CHECK(!dir.empty());
    char last = dir.back();
    CHECK(last == '\\' || last == '/');
}

TEST_CASE(get_executable_dir_points_to_a_real_existing_directory) {
    // Независимая проверка через std::filesystem — не переиспользует
    // GetModuleFileNameW из PathUtils.cpp, а проверяет результат "снаружи",
    // как это делал бы любой код, который получит эту строку и попробует
    // ею воспользоваться (например, Logger::Init).
    std::string dir = paths::getExecutableDir();
    std::error_code ec;
    bool exists = std::filesystem::exists(dir, ec);
    bool isDirectory = std::filesystem::is_directory(dir, ec);
    CHECK(exists);
    CHECK(isDirectory);
}

TEST_CASE(get_executable_dir_is_deterministic_within_one_process) {
    // Путь к своему же .exe не может измениться между двумя вызовами в
    // рамках одного запуска процесса — если тест это не подтверждает,
    // значит где-то в буфере/переиспользуемых данных есть баг.
    std::string first = paths::getExecutableDir();
    std::string second = paths::getExecutableDir();
    CHECK(first == second);
}

TEST_CASE(resolve_next_to_executable_appends_filename_to_directory) {
    std::string dir = paths::getExecutableDir();
    std::string result = paths::resolveNextToExecutable("server_log.txt");
    CHECK(result == dir + "server_log.txt");
}

TEST_CASE(resolve_next_to_executable_with_different_filenames) {
    // Не хардкодим одно конкретное имя файла — на случай, если в
    // Config.hpp когда-нибудь поменяется kDefaultLogFileName/
    // kDefaultClientLogFileName, эта функция всё равно должна корректно
    // работать с любым именем файла, а не только с тем, что используется
    // сейчас в проекте.
    CHECK(paths::resolveNextToExecutable("client_log.txt") ==
        paths::getExecutableDir() + "client_log.txt");
    CHECK(paths::resolveNextToExecutable("anything.dat") ==
        paths::getExecutableDir() + "anything.dat");
}

TEST_CASE(resolve_next_to_executable_with_empty_filename_returns_directory_itself) {
    // Граничный случай: пустое имя файла -> результат должен быть просто
    // директорией (с завершающим разделителем), а не какой-то мусорной
    // строкой.
    CHECK(paths::resolveNextToExecutable("") == paths::getExecutableDir());
}

TEST_CASE(resolve_next_to_executable_result_is_under_an_existing_directory) {
    // Ещё одна независимая от внутренней реализации проверка: то, что
    // возвращает resolveNextToExecutable, должно быть путём, чья
    // родительская директория реально существует на диске — то есть
    // ofstream по этому пути реально сможет создать файл, а не упадёт
    // с "директория не найдена".
    std::string result = paths::resolveNextToExecutable("some_test_file.tmp");
    std::filesystem::path resultPath(result);
    std::error_code ec;
    CHECK(std::filesystem::exists(resultPath.parent_path(), ec));
}
