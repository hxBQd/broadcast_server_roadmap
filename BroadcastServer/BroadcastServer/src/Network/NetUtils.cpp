#include "Network/NetUtils.hpp"

namespace net {


    namespace detail {
        bool interpretSelectResult(int selectResult, bool socketIsInWriteSet, int soError) {
            if (selectResult <= 0) {
                return false; // 0 -> таймаут истёк; < 0 -> ошибка самого select()
            }
            if (!socketIsInWriteSet) {
                return false; // защитная проверка: в теории 
                // не должно случаться при selectResult > 0 для одного сокета
            }
            // select() говорит "сокет готов к записи", но это не всегда
            // значит "подключение успешно" — нужно явно проверить SO_ERROR,
            // иначе неудачное подключение (например, RST от закрытого порта)
            // можно принять за успех.
            return soError == 0;
        }
    } // namespace detail


    bool connectWithTimeout(SOCKET sock, const sockaddr* addr, int addrLen,
        std::chrono::milliseconds timeout) {
        u_long nonBlocking = 1;
        // устанавливает неблокирующий режим для сокета
        // чтобы программа могла не зависать и работать дальше
        ioctlsocket(sock, FIONBIO, &nonBlocking);

        // попытка подключиться моментально
        // обычно успешна только на localhost
        int result = connect(sock, addr, addrLen);
        bool success = false;

        if (result == 0) {
            // Редкий случай (например, localhost) — подключились мгновенно.
            success = true;
        }
        // подключение пошло по сети - долгое
        else if (WSAGetLastError() == WSAEWOULDBLOCK) {
            fd_set writeSet;
            FD_ZERO(&writeSet);
            FD_SET(sock, &writeSet);

            timeval tv{}; // структура таймаута
            tv.tv_sec = static_cast<long>(timeout.count() / 1000);
            tv.tv_usec = static_cast<long>((timeout.count() % 1000) * 1000);
            // в архитектуре сокетов успешное подклчение - можно записать данные
            // кладём во множество на запись сокет, select усыпляет
            // поток пока сокет не готов к записи или не истечёт таймаут
            int selectResult = select(0, nullptr, &writeSet, nullptr, &tv);
            bool isInWriteSet = FD_ISSET(sock, &writeSet) != 0;

            int soError = 0;
            if (selectResult > 0 && isInWriteSet) {
                // select() говорит "сокет готов к записи", но это не всегда
                // значит "подключение успешно" — нужно явно проверить
                // SO_ERROR, иначе неудачное подключение можно принять за успех.
                int soErrorLen = sizeof(soError);
                // чтобы отличить ошибку от успеха
                getsockopt(sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soError), &soErrorLen);
            }
            // если 0, то успех - сокет подключён, 
            // иначе сервер прислал отказ и сокет записал в себя код ошибки
            success = detail::interpretSelectResult(selectResult, isInWriteSet, soError);

            // selectResult == 0 -> таймаут истёк, success остаётся false
        }
        // возвращаем сокет в режим блокирования потока
        u_long blocking = 0;
        ioctlsocket(sock, FIONBIO, &blocking);

        return success;
    }

} // namespace net

