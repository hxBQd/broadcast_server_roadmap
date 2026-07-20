#include "Network/Protocol.hpp"

namespace protocol {

    // Отправка с символом \n на конце — простой message framing.
    bool sendMsg(SOCKET sock, const std::string& msg) {
        std::string packet = msg + "\n";
        size_t total = 0;
        const size_t length = packet.length();
        while (total < length) {
            int sent = send(sock, 
                packet.c_str() + total,  
                // pointer ariphmetic 
                // const char* + size_t
                static_cast<int>(length - total), 0);
            if (sent <= 0) return false;
            total += static_cast<size_t>(sent);
        }
        return true;
    }

    // Чтение до символа \n 
    // (решает проблему TCP-сегментов/склейки пакетов).
    bool recvMsg(SOCKET sock, std::string& out_msg) {
        out_msg.clear();
        char c;
        while (true) {
            int result = recv(sock, &c, 1, 0);
            if (result <= 0) return false;
            if (c == '\n') break;
            if (c != '\r') out_msg += c;
        }
        return true;
    }

} // namespace protocol
