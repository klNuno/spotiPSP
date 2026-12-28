#pragma once
// A server that takes the connection and hangs up, for tests/access_point.cpp.
#include "Packet.h"
#include "platform/WrappedMutex.h"
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
struct PlainConnection {
    static inline std::string last;
    void connectToAp(std::string address){last=address;throw std::runtime_error("down");}
    std::vector<uint8_t> recvPacket(){return {};}
    std::vector<uint8_t> sendPrefixPacket(const std::vector<uint8_t>&,const std::vector<uint8_t>&){return {};}
    void closeSocket(){}
};
struct ShannonConnection {
    void sendPacket(uint8_t,std::vector<uint8_t>&){}
    std::unique_ptr<Packet> recvPacket(){std::vector<uint8_t> none;return std::make_unique<Packet>(0xAC,none);}
    void wrapConnection(std::shared_ptr<PlainConnection>,std::vector<uint8_t>&,std::vector<uint8_t>&){}
};
