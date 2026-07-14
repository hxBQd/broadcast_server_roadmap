#ifndef CLIENTSERVICE_HPP
#define CLIENTSERVICE_HPP

#include <string>
#include <thread>
#include <atomic>

class ClientService {
public:
    ClientService();
    ~ClientService();

    bool connectToServer(const std::string& ip, int port, const std::string& nickname);
    void disconnect();
    bool sendMessage(const std::string& text);

private:
    void receiveMessages();

    int client_socket;
    std::atomic<bool> is_connected;
    std::string current_nickname;
    std::thread receiver_thread;
};

#endif // CLIENTSERVICE_HPP

