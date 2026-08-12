#include "TestRunner.hpp"
#include "Core/HandshakeProtocol.hpp"
#include "Core/Config.hpp"
#include <string>

TEST_CASE(handshake_protocol_constants_check) {
    std::string ackPrefix = handshake::kNicknameAckPrefix;
    std::string takenError = handshake::kNicknameTakenError;

    CHECK(ackPrefix == "NICK:");
    CHECK(takenError == "ERROR: Nickname already taken.");
}

TEST_CASE(config_default_log_names_check) {
    std::string serverLog = config::kDefaultLogFileName;
    std::string clientLog = config::kDefaultClientLogFileName;

    CHECK(serverLog == "server_log.txt");
    CHECK(clientLog == "client_log.txt");
}
