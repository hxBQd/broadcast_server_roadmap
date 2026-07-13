#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <algorithm>
#include <atomic> // Для потокобезопасного флага работы сервера

// Подключаем заголовочные файлы Winsock2 для Windows
#include <winsock2.h>
#include <ws2tcpip.h>

// Указываем линковщику Visual Studio подключить библиотеку ws2_32.lib
#pragma comment(lib, "ws2_32.lib")

// Структура для хранения данных о клиенте
struct ClientInfo {
    SOCKET socket;
    std::string nickname;
};

// Структуры для хранения подключенных клиентов
std::vector<ClientInfo> clients;
std::mutex clients_mutex;
SOCKET global_server_socket = INVALID_SOCKET;
std::atomic<bool> is_server_running(true);

// --- ГРАЦИОЗНОЕ ЗАВЕРШЕНИЕ (Graceful Shutdown) ---
// Эта функция вызывается Windows при нажатии Ctrl+C или закрытии окна
BOOL WINAPI ConsoleCtrlHandler(DWORD ctrlType) {
    if (ctrlType == CTRL_C_EVENT || ctrlType == CTRL_CLOSE_EVENT) {
        std::cout << "\n🛑 Shutdown signal received. Cleaning up resources...\n";
        is_server_running = false;

        // Блокируем accept(), принудительно закрывая слушающий сокет
        if (global_server_socket != INVALID_SOCKET) {
            closesocket(global_server_socket);
        }

        // Закрываем сокеты всех подключенных клиентов
        std::lock_guard<std::mutex> lock(clients_mutex);
        for (const auto& client : clients) {
            closesocket(client.socket);
        }
        clients.clear();

        WSACleanup();
        std::cout << "👋 Server shut down gracefully. Goodbye!\n";

        // Возвращаем TRUE, сообщая ОС, что мы сами обработали закрытие
        ExitProcess(0);
        return TRUE;
    }
    return FALSE;
}

// --- ОБРАБОТКА КЛИЕНТА ---
void handleClient(SOCKET client_socket) {

    char buffer[4096]; // Буфер для входящих сообщений
    std::string nickname = "Anonymous" + std::to_string(client_socket);

    // 1. Рукопожатие (Handshake): Ждем, пока клиент пришлет свой никнейм
    int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);
    if (bytes_received > 0) {
        buffer[bytes_received] = '\0';
        nickname = std::string(buffer);
        // Очищаем строку от возможных символов переноса строки (\r, \n)
        nickname.erase(std::remove(nickname.begin(), nickname.end(), '\n'), nickname.end());
        nickname.erase(std::remove(nickname.begin(), nickname.end(), '\r'), nickname.end());
    }
    else {
        closesocket(client_socket);
        return;
    }

    // Записываем никнейм в структуру клиента
    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        for (auto& client : clients) {
            if (client.socket == client_socket) {
                client.nickname = nickname;
                break;
            }
        }
    }

    //std::cout << "✅ Thread started for client socket: " << client_socket << "\n";
    // Оповещаем чат о новом пользователе
    std::string join_msg = "📢 " + nickname + " joined the chat!";
    std::cout << join_msg << "\n";
    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        for (const auto& client : clients) {
            if (client.socket != client_socket) {
                send(client.socket, join_msg.c_str(), join_msg.length(), 0);
            }
        }
    }

    // 2. Main cycle exchanging messages
    while (is_server_running) {
        // Читаем данные из сокета
        int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);

        if (bytes_received <= 0) {
            // Если bytes_received == 0, клиент закрыл соединение корректно
            // Если < 0, произошла ошибка (например, обрыв сети)
            std::cout << "⚠️ Client disconnected: " << client_socket << "\n";
            break;
        }

        // Ставим терминальный нуль, чтобы превратить массив байт в C-строку
        buffer[bytes_received] = '\0';
        std::string message = "Client [" + nickname + "]: " + std::string(buffer);
        std::cout << "Broadcasting: socket #" << std::to_string(client_socket) << ' ' << message << "\n";

        // Рассылаем сообщение всем подключенным клиентам, кроме отправителя
        {
            std::lock_guard<std::mutex> lock(clients_mutex);
            for (const auto& client : clients) {
                if (client.socket != client_socket) {
                    send(client.socket, message.c_str(), message.length(), 0);
                }
            }
        }
    }

    // --- Блок обработки отключения ---
    // Удаляем клиента из общего списка
    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        clients.erase(std::remove_if(clients.begin(), clients.end(),
            [client_socket](const ClientInfo& c) { return c.socket == client_socket; }),
            clients.end());
    }

    // Оповещаем чат об уходе пользователя
    std::string leave_msg = "🚪 " + nickname + " left the chat.";
    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        for (const auto& client : clients) {
            send(client.socket, leave_msg.c_str(), leave_msg.length(), 0);
        }
    }

    // Закрываем сокет
    closesocket(client_socket);
}

void runServer(int port) {
    // 1. Инициализация Winsock (обязательно для Windows)
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "❌ WSAStartup failed.\n";
        return;
    }

    // 2. Создание сокета
    // AF_INET - IPv4, SOCK_STREAM - TCP (надежная передача данных)
    SOCKET server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket == INVALID_SOCKET) {
        std::cerr << "❌ Socket creation failed.\n";
        WSACleanup();
        return;
    }

    global_server_socket = server_socket; // Сохраняем для Ctrl+C обработчика
   
    // Регистрируем перехватчик системных сигналов Windows
    if (!SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE)) {
        std::cerr << "❌ Could not set control handler.\n";
    }

    // 3. Настройка адреса и привязка сокета (Bind)
    sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    // Слушаем на всех сетевых интерфейсах
    // передаётся заглушка вида 0.0.0.0
    server_addr.sin_port = htons(port);
    // Переводим порт в сетевой порядок байт
    // насколько я понял из little endian в big endian переводят short number - 16 bit - 2 byte
    // number: 0x1234 little endian: 0x3412 big endian: 0x1234
    //                            младшие адреса -> старшие адреса

    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        std::cerr << "❌ Bind failed. Port might be in use.\n";
        closesocket(server_socket);
        WSACleanup();
        return;
    }

    // 4. Переход в режим ожидания (Listen)
    if (listen(server_socket, SOMAXCONN) == SOCKET_ERROR) {
        std::cerr << "❌ Listen failed.\n";
        closesocket(server_socket);
        WSACleanup();
        return;
    }

    std::cout << "🚀 Broadcast server is listening on port " << port << "...\n";
    std::cout << "Press Ctrl+C to shutdown gracefully.\n";


    // 5. Главный цикл принятия подключений (Accept loop)
    while (is_server_running) {
        sockaddr_in client_addr;
        int client_size = sizeof(client_addr);

        // accept блокирует выполнение и ждет, пока кто-то не подключится
        SOCKET client_socket = accept(server_socket, (struct sockaddr*)&client_addr, &client_size);

        if (!is_server_running) break; // Прерываем цикл, если сервер выключается

        if (client_socket == INVALID_SOCKET) {
            std::cerr << "⚠️ Accept failed.\n";
            continue;
        }

        std::cout << "✅ New client connected!\n";

        // Защищаем доступ к вектору мьютексом и добавляем клиента
        {
            std::lock_guard<std::mutex> lock(clients_mutex);
            clients.push_back({ client_socket, "Anonymous" + std::to_string(client_socket)});
        }

        // Создаем отдельный поток для общения с этим клиентом
        // .detach() позволяет потоку работать самостоятельно в фоне
        std::thread(handleClient, client_socket).detach();
    }

    // Очистка ресурсов
    closesocket(server_socket);
    WSACleanup();
}

void runClient(const std::string& host, int port) {
    std::cout << "🔌 Connecting to server at " << host << ":" << port << "...\n";

    // 1. Инициализация Winsock (как и в сервере)
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "❌ WSAStartup failed.\n";
        return;
    }

    // 2. Создание сокета клиента
    SOCKET client_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (client_socket == INVALID_SOCKET) {
        std::cerr << "❌ Socket creation failed.\n";
        WSACleanup();
        return;
    }

    // 3. Настройка адреса сервера, к которому будем подключаться
    sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);

    // Функция inet_pton конвертирует строку "127.0.0.1" в числовой IP-адрес.
    // Она преобразует 4 десятичных числа в 32-битное значение и записывает его
    // в server_addr.sin_addr.S_un.S_addr в сетевом порядке байт (big-endian).
    //
    // 127.0.0.1 в двоичном виде (по байтам):
    //   127 = 01111111
    //     0 = 00000000
    //     0 = 00000000
    //     1 = 00000001
    //
    // В сетевом (big-endian) порядке: 0x7F000001
    //   01111111 00000000 00000000 00000001
    //
    // На little-endian машине (x86/x64) это же 32-битное значение в памяти
    // хранится как байты: 01 00 00 7F, но само число остаётся 0x7F000001.
    //
    // При чтении как uint32_t (b.sin_addr.S_un.S_addr) на Windows это поле
    // часто оказывается в host byte order, поэтому на little-endian системе
    // ты видишь 0x0100007F, а не 0x7F000001.
    //
    // Для сокет-API это неважно: inet_pton записывает адрес в том формате,
    // который expects Winsock, и дальше sin_addr используется «как есть».
    if (inet_pton(AF_INET, host.c_str(), &server_addr.sin_addr) <= 0) {
        std::cerr << "❌ Invalid address / Address not supported.\n";
        closesocket(client_socket);
        WSACleanup();
        return;
    }

    // 4. Подключение к серверу
    if (connect(client_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        std::cerr << "❌ Connection Failed.\n";
        closesocket(client_socket);
        WSACleanup();
        return;
    }

    std::cout << "✅ Successfully connected to the server!\n";

    // Запрашиваем никнейм перед началом общения
    std::cout << "Enter your nickname: ";
    std::string nickname;
    std::getline(std::cin, nickname);
    if (nickname.empty()) nickname = "Anonymous" + std::to_string(client_socket);

    // Первым сообщением отправляем никнейм на сервер
    send(client_socket, nickname.c_str(), nickname.length(), 0);

    std::cout << "\nWelcome to the chat, " << nickname << "!\n";
    std::cout << "Type your messages below (or type 'quit' to exit):\n";
    std::cout << "--------------------------------------------------\n";

    // Создаем фоновый поток для получения сообщений от сервера
    std::thread receiver_thread([client_socket]() {
        char buffer[4096];
        while (true) {
            int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);
            if (bytes_received <= 0) {
                std::cout << "\n❌ Server closed connection.\n";
                break;
            }
            buffer[bytes_received] = '\0';
            std::cout << "\r" << buffer << "\n> ";
            std::cout.flush();
        }
    });
    // Отсоединяем поток, чтобы он работал сам по себе
    receiver_thread.detach();

    // Главный поток: читаем ввод с клавиатуры и отправляем на сервер
    std::string user_input;
    while (true) {
        std::cout << "> ";
        std::getline(std::cin, user_input);

        if (user_input == "quit") {
            break;
        }

        if (!user_input.empty()) {
            send(client_socket, user_input.c_str(), user_input.length(), 0);
        }
    }

    // 5. Корректное закрытие
    std::cout << "🔌 Closing connection...\n";
    closesocket(client_socket);
    WSACleanup();
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage:\n"
            << "  " << argv[0] << " start [--port <port>]\n"
            << "  " << argv[0] << " connect [--host <host>] [--port <port>]\n";
        return 1;
    }

    std::string command = argv[1];
    int default_port = 8080;
    std::string default_host = "127.0.0.1";

    for (int i = 2; i < argc; i++) {
        if (std::string(argv[i]) == "--port" && i + 1 < argc) {
            default_port = std::stoi(argv[++i]);
        }
        else if (std::string(argv[i]) == "--host" && i + 1 < argc) {
            default_host = argv[++i];
        }
    }

    if (command == "start") {
        runServer(default_port);
    }
    else if (command == "connect") {
        runClient(default_host, default_port);
    }
    else {
        std::cerr << "Error: Unknown command '" << command << "'\n";
        return 1;
    }

    return 0;
}