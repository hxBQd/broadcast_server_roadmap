#pragma once
#include <chrono>

// Ответ на TODO 13: константы, которые раньше были "магическими числами"
// (3, потом 5 секунд, захардкоженные в двух местах Client.cpp), теперь
// именованы и лежат в одном месте. Для проекта такого масштаба (учебный
// CLI, без деплоя/операторов, которым нужно на лету менять таймауты)
// заводить JSON/YAML-конфиг — это оверинжиниринг (YAGNI). Если бы это был
// реальный продакшен-сервис — да, эти значения уехали бы в конфиг-файл.
namespace config {

    // Ответ на TODO 9: вместо фиксированной паузы — экспоненциальный backoff
    // с потолком. Так профессионалы избегают долбёжки сервера коротким
    // фиксированным интервалом (лишняя нагрузка на сеть/сервер при массовом
    // падении множества клиентов одновременно) и одновременно не заставляют
    // ждать слишком долго при первой неудаче.
    constexpr auto kReconnectDelayInitial = std::chrono::seconds(1);
    constexpr auto kReconnectDelayMax = std::chrono::seconds(30);
    constexpr int kReconnectBackoffMultiplier = 2;

    // Таймаут на сам connect() — см. TODO 14: без явного таймаута connect()
    // может блокироваться десятками секунд на уровне ОС, если адрес
    // недостижим, но пакеты не отбрасываются с явным RST (просто "молчание"
    // в сети/файрвол дропает SYN). Это выглядит как "зависание консоли".
    constexpr auto kConnectTimeout = std::chrono::seconds(5);

    inline const char* kDefaultLogFileName = "server_log.txt";
    inline const char* kDefaultClientLogFileName = "client_log.txt";

} // namespace config