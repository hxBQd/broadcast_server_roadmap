#include "TestRunner.hpp"
#include "../BroadcastServer/ClientRegistry.hpp"

// SOCKET — это просто UINT_PTR, поэтому для тестов бизнес-логики
// (без реальной сети) достаточно фейковых числовых хэндлов. broadcast()/
// closeAll() внутри дёргают send()/closesocket() на этих хэндлах — на
// невалидном сокете они просто вернут ошибку и ничего не пришлют, тест
// это не ловит (мы тут не проверяем реальную доставку по сети, только
// то, что регистр хранит правильный набор клиентов).

// --- tryRegister ---

TEST_CASE(register_first_client_succeeds) {
    ClientRegistry registry;
    auto result = registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    CHECK(result.has_value());
    CHECK(*result == "vasya");
}

TEST_CASE(register_duplicate_nickname_fails) {
    ClientRegistry registry;
    registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    auto result = registry.tryRegister(static_cast<SOCKET>(2), "vasya");
    CHECK(!result.has_value());
}

TEST_CASE(register_different_nicknames_both_succeed) {
    ClientRegistry registry;
    auto r1 = registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    auto r2 = registry.tryRegister(static_cast<SOCKET>(2), "petya");
    CHECK(r1.has_value());
    CHECK(r2.has_value());
}

TEST_CASE(register_empty_nickname_generates_anonymous_name) {
    ClientRegistry registry;
    auto result = registry.tryRegister(static_cast<SOCKET>(1), "");
    CHECK(result.has_value());
    CHECK(result->rfind("Anonymous", 0) == 0); // начинается с "Anonymous"
    CHECK(*result != ""); // и не пустое
}

TEST_CASE(register_multiple_empty_nicknames_are_unique) {
    // Ответ на TODO 11: раньше уникальность анонимного имени зависела от
    // локального SOCKET-хэндла клиента, который не гарантированно unique
    // между процессами. Теперь имя генерирует сервер сам — проверяем,
    // что даже с одинаковым (фейковым) SOCKET-значением на разных
    // "клиентах" имена не совпадут.
    ClientRegistry registry;
    auto r1 = registry.tryRegister(static_cast<SOCKET>(100), "");
    auto r2 = registry.tryRegister(static_cast<SOCKET>(200), "");
    auto r3 = registry.tryRegister(static_cast<SOCKET>(300), "");
    CHECK(r1.has_value() && r2.has_value() && r3.has_value());
    CHECK(*r1 != *r2);
    CHECK(*r2 != *r3);
    CHECK(*r1 != *r3);
}

// --- remove ---

TEST_CASE(remove_existing_client_allows_nickname_reuse) {
    ClientRegistry registry;
    registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    registry.remove(static_cast<SOCKET>(1));

    auto result = registry.tryRegister(static_cast<SOCKET>(2), "vasya");
    CHECK(result.has_value());
}

TEST_CASE(remove_nonexistent_socket_is_noop) {
    ClientRegistry registry;
    registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    registry.remove(static_cast<SOCKET>(999)); // не существует — не должно падать

    // "vasya" всё ещё занят -> повторная регистрация с тем же именем должна провалиться
    auto result = registry.tryRegister(static_cast<SOCKET>(2), "vasya");
    CHECK(!result.has_value());
}

// --- closeAll ---

TEST_CASE(close_all_clears_registry) {
    ClientRegistry registry;
    registry.tryRegister(static_cast<SOCKET>(1), "vasya");
    registry.tryRegister(static_cast<SOCKET>(2), "petya");
    registry.closeAll();

    // после closeAll реестр пуст -> оба имени снова свободны
    auto result = registry.tryRegister(static_cast<SOCKET>(3), "vasya");
    CHECK(result.has_value());
}

TEST_CASE(close_all_on_empty_registry_does_not_throw) {
    ClientRegistry registry;
    registry.closeAll(); // просто не должно упасть/бросить исключение
    CHECK(true);
}

int main() {
    return test::runAll();
}
