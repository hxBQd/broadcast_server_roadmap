#include "Network/NetUtils.hpp"

namespace net {

    bool connectWithTimeout(SOCKET sock, const sockaddr* addr, int addrLen,
        std::chrono::milliseconds timeout) {
        u_long nonBlocking = 1;
        ioctlsocket(sock, FIONBIO, &nonBlocking);

        int result = connect(sock, addr, addrLen);
        bool success = false;

        if (result == 0) {
            // Редкий случай (например, localhost) — подключились мгновенно.
            success = true;
        }
        else if (WSAGetLastError() == WSAEWOULDBLOCK) {
            fd_set writeSet;
            FD_ZERO(&writeSet);
            FD_SET(sock, &writeSet);

            timeval tv{};
            tv.tv_sec = static_cast<long>(timeout.count() / 1000);
            tv.tv_usec = static_cast<long>((timeout.count() % 1000) * 1000);

            int selectResult = select(0, nullptr, &writeSet, nullptr, &tv);
            if (selectResult > 0 && FD_ISSET(sock, &writeSet)) {
                // select() говорит "сокет готов к записи", но это не всегда
                // значит "подключение успешно" — нужно явно проверить
                // SO_ERROR, иначе неудачное подключение можно принять за успех.
                int soError = 0;
                int soErrorLen = sizeof(soError);
                getsockopt(sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soError), &soErrorLen);
                success = (soError == 0);
            }
            // selectResult == 0 -> таймаут истёк, success остаётся false
        }

        u_long blocking = 0;
        ioctlsocket(sock, FIONBIO, &blocking);

        return success;
    }

} // namespace net

