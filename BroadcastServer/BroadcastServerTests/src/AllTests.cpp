#include "TestRunner.hpp"
#include "Network/WinsockGuard.hpp"
#include "Core/Logger.hpp"
#include <winsock2.h>

// Говорим линкеру прицепить библиотеку сокетов для тестов
#pragma comment(lib, "ws2_32.lib")

int main() {
    // Нужен для ServerIntegrationTests.cpp — единственного теста, который
    // реально открывает сокеты. ClientRegistryTests.cpp/CliTests.cpp он
    // не нужен, но WSAStartup один раз на весь процесс тестов дешевле,
    // чем думать, какой конкретно тест его потребует.
    WinsockGuard winsock;
    int code = test::runAll();
    Logger::Shutdown();
    return code;
}
