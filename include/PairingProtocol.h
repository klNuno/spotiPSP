#pragma once

#include <Crypto.h>
#include <LoginBlob.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct PairingReply {
    int status = 400;
    std::string body;
    std::shared_ptr<LoginBlob> credentials;
};

class PairingProtocol {
    Crypto crypto;
    std::string deviceId;
    std::string deviceName;
    std::shared_ptr<LoginBlob> decode(const std::map<std::string, std::string>&);
public:
    PairingProtocol(std::string id, std::string name);
    PairingReply handle(const std::string& method, const std::string& target,
                        const std::string& body);
    static std::shared_ptr<LoginBlob> stored(const std::string& json);
};

std::vector<uint8_t> pairingAnnouncement(const std::string& id, const std::string& name,
                                       uint16_t port, const uint8_t ip[4], uint32_t ttl = 120);
