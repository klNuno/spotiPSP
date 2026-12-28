#pragma once
#include "PairingProtocol.h"
#include <cstdint>

class PairingServer {
    PairingProtocol protocol;
    std::string id, name, request;
    int listener = -1, multicast = -1, client = -1;
    uint16_t port = 0;
    uint8_t ip[4] = {}, neighbour = 0;
    uint64_t clientDeadline = 0, announceAt = 0, replyAt = 0, greetAt = 0;
    bool discovery = false;
    void closeClient();
    void announce(uint32_t ttl);
    void greet();
    void respond(int status, const std::string& body);
    std::shared_ptr<LoginBlob> readClient();
public:
    PairingServer(const std::string& deviceId, const std::string& deviceName);
    ~PairingServer();
    PairingServer(const PairingServer&) = delete;
    PairingServer& operator=(const PairingServer&) = delete;
    bool start();
    std::shared_ptr<LoginBlob> poll();
    std::string address() const;
    bool discoverable() const { return discovery; }
};
