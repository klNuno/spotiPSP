#include "Pairing.h"
#include <cassert>
#include <chrono>
#include <iostream>

int main() {
    const std::string id = "pairing-test-device";
    assert(!PairingProtocol::stored("{}"));
    assert(!PairingProtocol::stored("{\"username\":\"test\",\"authType\":1,\"authData\":\"!!\"}"));
    assert(!PairingProtocol::stored("{\"username\":\"test\",\"authType\":1.5,\"authData\":\"AQ==\"}"));
    assert(!PairingProtocol::stored("{\"username\":\"test\",\"authType\":5,\"authData\":\"AQ==\"}"));
    auto stored = PairingProtocol::stored("{\"username\":\"test\",\"authType\":1,\"authData\":\"AQ==\"}");
    assert(stored && stored->username == "test" && stored->authData == std::vector<uint8_t>{1});
    uint8_t ip[] = {192, 0, 2, 1};
    auto packet = pairingAnnouncement(id, "spotiPSP", 54321, ip, 0);
    assert(packet[2] == 0x84 && packet[7] == 4);
    size_t offset = 12;
    for (int type : {12, 33, 16, 1}) {
        while (packet.at(offset)) offset += packet.at(offset) + 1;
        ++offset;
        assert(packet.at(offset) == 0 && packet.at(offset + 1) == type);
        assert(packet.at(offset + 4) == 0 && packet.at(offset + 5) == 0 &&
               packet.at(offset + 6) == 0 && packet.at(offset + 7) == 0);
        size_t length = packet.at(offset + 8) * 256 + packet.at(offset + 9);
        if (type == 33) assert(packet.at(offset + 14) * 256 + packet.at(offset + 15) == 54321);
        if (type == 1) assert(length == 4 && packet.at(offset + 10) == 192 && packet.at(offset + 13) == 1);
        offset += 10 + length;
    }
    assert(offset == packet.size());

    PairingServer server(id, "spotiPSP");
    assert(server.start());
    std::cout << server.address() << std::endl;
    auto until = std::chrono::steady_clock::now() + std::chrono::seconds(45);
    while (std::chrono::steady_clock::now() < until) {
        if (auto credentials = server.poll()) {
            assert(credentials->username == "test+receiver");
            assert(credentials->authType == 1);
            assert(credentials->authData == std::vector<uint8_t>(200, 0x42));
            std::cout << "PASS pairing: encrypted credentials, stored format, DNS records" << std::endl;
            return 0;
        }
    }
    return 1;
}
