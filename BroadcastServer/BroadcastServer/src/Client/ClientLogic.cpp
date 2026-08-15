#include "Client/ClientLogic.hpp"
#include "Core/HandshakeProtocol.hpp"
#include "Core/Config.hpp"
#include <algorithm>

namespace client_logic {

    HandshakeResult parseHandshakeReply(const std::string& reply, const std::string& requestedNickname) {
        // rfind(prefix, 0) == 0 -- это "начинается ровно с позиции 0", а не
        // "содержит где-то внутри". Разница принципиальна: сообщение чата
        // от другого пользователя вида "hello NICK:Bob typed this" не
        // должно ложно приниматься за ack хэндшейка только потому, что
        // подстрока "NICK:" где-то в нём встретилась.
        if (reply.rfind(handshake::kNicknameTakenError, 0) == 0) {
            return { HandshakeOutcome::NicknameTaken, "" };
        }

        std::string ackPrefix = handshake::kNicknameAckPrefix;
        if (reply.rfind(ackPrefix, 0) == 0) {
            return { HandshakeOutcome::Accepted, reply.substr(ackPrefix.size()) };
        }

        return { HandshakeOutcome::UnexpectedReply, requestedNickname };
    }

    std::chrono::seconds nextBackoffDelay(std::chrono::seconds current) {
        return std::min(current * config::kReconnectBackoffMultiplier, config::kReconnectDelayMax);
    }

    //bool isExtendedKeyPrefix(int rawGetchResult) {
    //    return rawGetchResult == 0 || rawGetchResult == 0xE0;
    //}

    //bool isAcceptablePrintableChar(unsigned char c) {
    //    return (c >= 32 && c <= 126) || c >= 128;
    //}

} // namespace client_logic
