//#pragma once
//
//#include <string>
//
//// Структура для хранения информации о подключенном клиенте
//struct ClientInfo {
//    int socket;             // Дескриптор сокета клиента
//    std::string nickname;   // Имя пользователя (если реализовано)
//    std::string ipAddress;  // IP-адрес для логирования
//
//    // Конструктор по умолчанию (для удобства создания)
//    ClientInfo() : socket(-1), nickname("Unknown"), ipAddress("") {}
//
//    // Конструктор с параметрами
//    ClientInfo(int sock, const std::string& ip)
//        : socket(sock), nickname("Unknown"), ipAddress(ip) {}
//};
//

#pragma once
#include <string>
#include <winsock2.h>

struct ClientInfo {
    SOCKET socket;
    std::string nickname;
    bool isAuthenticated = false; // Поможет не рассылать сообщения до ввода ника
};