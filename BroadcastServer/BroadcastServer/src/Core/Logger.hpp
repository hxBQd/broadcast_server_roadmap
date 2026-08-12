#pragma once
#include <string>
#include <mutex>
#include <fstream>
#include <cstdint>

// Логгер — сквозная задача (cross-cutting concern), поэтому НЕ должен
// зависеть от Winsock/SOCKET. Вместо SOCKET принимает произвольный
// числовой идентификатор контекста (можно передать socket-хэндл,
// приведённый к uintptr_t, id потока, что угодно).
// kNoContext используется, когда контекст не привязан к конкретному клиенту.
class Logger {
public:
    static constexpr std::uintptr_t kNoContext = 0;

    static void Init(const std::string& filename);
    static void Log(const std::string& level, const std::string& message,
        std::uintptr_t contextId = kNoContext);
    static void Shutdown();

private:
    static std::mutex log_mutex_;
    static std::ofstream log_file_;
};

