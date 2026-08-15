#include "TestRunner.hpp"
#include "Core/Logger.hpp"
#include <fstream>
#include <sstream>
#include <filesystem>
#include <regex>

// === Особенность этого файла: Logger хранит состояние в static-полях ===
//
// В отличие от ClientRegistry (создаём новый объект на каждый TEST_CASE —
// полная изоляция бесплатно) у Logger состояние (log_mutex_, log_file_) —
// static, общее на весь процесс BroadcastServerTests.exe. Это значит:
// все тесты в этом файле физически используют ОДИН И ТОТ ЖЕ log_file_,
// и порядок выполнения тестов может на них влиять, если не быть
// аккуратным. Поэтому почти каждый тест здесь начинается с явного
// Logger::Init(<свой файл>) — это не паранойя, а обязательное условие
// изоляции при работе с синглтоном/глобальным состоянием.
//
// (Из этого же наблюдения родился тест init_called_twice_switches_to_the_new_file
// ниже — он вскрыл реальный баг в Logger::Init(), уже исправленный в
// Logger.cpp: см. комментарий там.)

namespace {

    std::string readFile(const std::string& path) {
        std::ifstream in(path);
        std::stringstream buffer;
        buffer << in.rdbuf();
        return buffer.str();
    }

    void removeIfExists(const std::string& path) {
        std::error_code ec;
        std::filesystem::remove(path, ec); // ошибку намеренно игнорируем — это просто уборка за тестом
    }


    // RAII-обёртка вокруг Logger::Init()/Shutdown() для тестов.
    //
    // Раньше removeIfExists(testFile) в конце теста иногда молча
    // проваливался: Logger::log_file_ — static std::ofstream, общий на
    // весь процесс BroadcastServerTests.exe, и он оставался открытым до
    // следующего Init() (или до конца процесса). На Windows нельзя
    // удалить файл, пока хоть один хэндл на него открыт этим же
    // процессом (нет FILE_SHARE_DELETE у std::ofstream по умолчанию) —
    // отсюда и "файл остаётся почему-то".
    //
    // Теперь каждый тест сам закрывает за собой файл через деструктор —
    // симметрично test::CapturedStream, и по той же причине: работает
    // даже если CHECK ниже упадёт по пути (стек размотается, деструктор
    // всё равно вызовется), а не только при штатном завершении теста.
    class ScopedLoggerFile {
    public:
        explicit ScopedLoggerFile(const std::string& path) : path_(path) {
            removeIfExists(path_); // на случай мусора от прошлого падения
            Logger::Init(path_);
        }
        ~ScopedLoggerFile() {
            Logger::Shutdown();
            removeIfExists(path_);
        }
        ScopedLoggerFile(const ScopedLoggerFile&) = delete;
        ScopedLoggerFile& operator=(const ScopedLoggerFile&) = delete;
    private:
        std::string path_;
    };

} // namespace

// --- формат сообщения (проверяем через stdout, который Log() пишет всегда) ---

TEST_CASE(log_writes_level_and_message_to_stdout) {
    test::CapturedStream capturedOut(std::cout);

    Logger::Log("INFO", "test message");

    std::string output = capturedOut.str();
    CHECK(output.find("[INFO]") != std::string::npos);
    CHECK(output.find("test message") != std::string::npos);
}

TEST_CASE(log_without_context_id_omits_socket_tag) {
    test::CapturedStream capturedOut(std::cout);

    Logger::Log("INFO", "no context here"); // contextId по умолчанию — kNoContext

    CHECK(capturedOut.str().find("[Socket") == std::string::npos);
}

TEST_CASE(log_with_context_id_includes_socket_tag) {
    test::CapturedStream capturedOut(std::cout);

    Logger::Log("ERROR", "something broke", 4242);

    std::string output = capturedOut.str();
    CHECK(output.find("[Socket 4242]") != std::string::npos);
}

TEST_CASE(log_timestamp_matches_expected_format) {
    // Не можем проверить конкретное время, но формат — можем, и должны:
    // именно по этому формату потом парсят/грепают логи в проде.
    test::CapturedStream capturedOut(std::cout);

    Logger::Log("INFO", "timestamp check");

    std::regex timestampPattern(R"(\[\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\])");
    CHECK(std::regex_search(capturedOut.str(), timestampPattern));
}

// --- запись в файл ---

TEST_CASE(init_then_log_appends_message_to_file) {
    const std::string testFile = "logger_test_basic.txt";

    ScopedLoggerFile guard(testFile);
    // Init() + гарантированный Shutdown()+remove() в конце теста

    Logger::Log("INFO", "hello from test");

    std::string content = readFile(testFile);
    CHECK(content.find("hello from test") != std::string::npos);

}

TEST_CASE(log_appends_rather_than_overwrites_existing_file) {
    // Init() открывает файл в режиме ios::app — это часть контракта,
    // важная в реальном использовании (иначе перезапуск сервера стирал
    // бы всю историю лога). Проверяем явно, а не полагаемся на то, что
    // "app" в коде выглядит правильно.
    const std::string testFile = "logger_test_append.txt";
    ScopedLoggerFile guard(testFile);

    Logger::Init(testFile);
    Logger::Log("INFO", "first line");
    Logger::Init(testFile); // повторная инициализация ТЕМ ЖЕ файлом — типичный паттерн при перезапуске
    Logger::Log("INFO", "second line");

    std::string content = readFile(testFile);
    CHECK(content.find("first line") != std::string::npos);
    CHECK(content.find("second line") != std::string::npos);
}

TEST_CASE(init_called_twice_switches_to_the_new_file) {
    // РЕГРЕССИОННЫЙ тест на найденный баг: до фикса в Logger.cpp этот
    // тест падал — вторая запись всё равно уходила в fileA, потому что
    // log_file_.open() на уже открытом потоке молча ничего не делает.
    const std::string fileA = "logger_test_switch_a.txt";
    const std::string fileB = "logger_test_switch_b.txt";

    // Два guard'а, в порядке создания A потом B. Уничтожаются в
    // ОБРАТНОМ порядке (B, потом A) — это ровно то, что нужно: к
    // моменту выхода из теста log_file_ реально указывает на fileB,
    // так что ~guardB закрывает его по-настоящему; ~guardA после этого
    // вызывает Shutdown() на уже закрытом потоке — безопасный no-op
    // (см. проверку is_open() внутри Logger::Shutdown()).
    ScopedLoggerFile guardA(fileA);
    Logger::Log("INFO", "goes to file A");

    ScopedLoggerFile guardB(fileB);
    Logger::Log("INFO", "goes to file B");

    std::string contentA = readFile(fileA);
    std::string contentB = readFile(fileB);

    CHECK(contentA.find("goes to file A") != std::string::npos);
    CHECK(contentA.find("goes to file B") == std::string::npos); // не должно было "утечь" в старый файл

    CHECK(contentB.find("goes to file B") != std::string::npos);
    CHECK(contentB.find("goes to file A") == std::string::npos);
}

TEST_CASE(log_still_writes_to_stdout_even_when_file_path_is_invalid) {
    // Init() с заведомо недоступным путём (несуществующий диск) — open()
    // молча провалится (is_open() == false), но Log() обязан продолжать
    // писать хотя бы в stdout, а не падать и не тихо терять вообще все логи.
    Logger::Init("Z:\\this\\path\\does\\not\\exist\\log.txt");

    test::CapturedStream capturedOut(std::cout);
    Logger::Log("INFO", "still visible on stdout");

    CHECK(capturedOut.str().find("still visible on stdout") != std::string::npos);
}
