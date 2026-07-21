#pragma once
#include <string>
#include <winsock2.h>

// просто данные, без поведения.
struct ClientInfo {
    SOCKET socket;
    std::string nickname;
};
