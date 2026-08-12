#pragma once
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <functional>

// Минималистичный harness в духе unittest из Python-проекта, но без
// внешних зависимостей (gtest/Catch2 через vcpkg — правильный выбор для
// реального продакшен-проекта, но для этого учебного CLI это лишняя
// зависимость, которую пока не с чем даже подключить — vcpkg не настроен).
//
// Использование:
//   TEST_CASE("registry_rejects_duplicate_nickname") {
//       ClientRegistry registry;
//       CHECK(registry.tryRegister(1, "vasya").has_value());
//       CHECK(!registry.tryRegister(2, "vasya").has_value());
//   }
//   int main() { return test::runAll(); }

namespace test {

    struct TestCase {
        std::string name;
        std::function<void()> fn;
    };

    inline std::vector<TestCase>& registry() {
        static std::vector<TestCase> instance;  // Выполняется ТОЛЬКО 1 раз!
        return instance;
    }

    inline int& failureCount() {
        static int count = 0;
        return count;
    }

    inline bool& currentTestFailed() {
        static bool failed = false;
        return failed;
    }

    struct Registrar {
        Registrar(const std::string& name, std::function<void()> fn) {
            registry().push_back({ name, std::move(fn) });
        }
    };

    inline void reportCheckFailure(const char* expr, const char* file, int line) {
        std::cerr << "    CHECK failed: " << expr << " (" << file << ":" << line << ")\n";
        currentTestFailed() = true;
        ++failureCount(); // теперь реально используется — см. итоговую сводку в runAll()
    }


    // Аналог @patch("sys.stderr", new_callable=StringIO) из питоновских
    // тестов: на время жизни объекта подменяет буфер потока (std::cout
    // или std::cerr) на свой собственный std::ostringstream, а в
    // деструкторе возвращает оригинальный буфер обратно — даже если тест
    // упал по CHECK или бросил исключение (RAII, а не ручной cleanup).
    //
    // Использование:
    //   test::CapturedStream capturedErr(std::cerr);
    //   parseArgs(argc, argv);
    //   CHECK(capturedErr.str().find("Error: ...") != std::string::npos);
    class CapturedStream {
    public:
        explicit CapturedStream(std::ostream& stream)
            : stream_(stream), originalBuf_(stream.rdbuf(buffer_.rdbuf())) {}
        // originalBuf_(stream.rdbuf(buffer_.rdbuf()))
        // тут buffer_.rdbuf() - возвращает адрес на "нашего" грузчика (в память)
        // stream.rdbuf(...) - устанавливает std::cout потоку нашего грузчика
        // и возвращает адрес старого грузчика (в консоль)
        // originalBuf_(...) - адрес грузчика (в консоль) сюда.
        ~CapturedStream() {
            stream_.rdbuf(originalBuf_);
        }

        std::string str() const { return buffer_.str(); }

        CapturedStream(const CapturedStream&) = delete;
        CapturedStream& operator=(const CapturedStream&) = delete;

    private:
        std::ostream& stream_;
        std::ostringstream buffer_;
        std::streambuf* originalBuf_; // тупой грузчик - несёт массив байт куда скажешь - в консоль, файл и т д
        // этот грузчик несёт в память (к себе походу сохраняет)
    };

    inline int runAll() {
        int total = static_cast<int>(registry().size());
        int passed = 0;

        for (auto& tc : registry()) {
            currentTestFailed() = false;
            std::cout << "[ RUN ] " << tc.name << "\n";
            try {
                tc.fn();
            }
            catch (const std::exception& e) {
                currentTestFailed() = true;
                ++failureCount();
                std::cerr << "    Uncaught exception: " << e.what() << "\n";
            }
            catch (...) {
                currentTestFailed() = true;
                ++failureCount();
                std::cerr << "    Uncaught unknown exception\n";
            }

            if (currentTestFailed()) {
                std::cout << "[ FAIL ] " << tc.name << "\n";
            }
            else {
                std::cout << "[ PASS ] " << tc.name << "\n";
                ++passed;
            }
        }

        std::cout << "\n" << passed << "/" << total << " tests passed.\n";
        if (failureCount() > 0) {
            std::cout << failureCount() << " assertion(s)/exception(s) failed in total.\n";
        }
        return (passed == total) ? 0 : 1;
    }

} // namespace test

#define TEST_CASE(name) \
    static void name(); \
    static test::Registrar registrar_##name(#name, name); \
    static void name()

#define CHECK(expr) \
    do { if (!(expr)) test::reportCheckFailure(#expr, __FILE__, __LINE__); } while (0)
