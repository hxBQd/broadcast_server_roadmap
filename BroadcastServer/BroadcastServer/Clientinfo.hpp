#pragma once
#include <string>
#include <winsock2.h>

// Аналог Task в models.py — просто данные, без поведения.
struct ClientInfo {
    SOCKET socket;
    std::string nickname;
};
