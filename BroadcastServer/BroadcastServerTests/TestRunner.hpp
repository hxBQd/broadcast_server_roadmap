#pragma once
#include <iostream>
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

    // < Нахуя тут эта функция нужна - нигде не используется !!!
    inline int& failureCount() {
        static int count = 0;
        return count;
    }
    // >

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
    }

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
                std::cerr << "    Uncaught exception: " << e.what() << "\n";
            }
            catch (...) {
                currentTestFailed() = true;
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
        return (passed == total) ? 0 : 1;
    }

} // namespace test

#define TEST_CASE(name) \
    static void name(); \
    static test::Registrar registrar_##name(#name, name); \
    static void name()

#define CHECK(expr) \
    do { if (!(expr)) test::reportCheckFailure(#expr, __FILE__, __LINE__); } while (0)
