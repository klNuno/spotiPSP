#ifndef PLAINCONNECTION_H
#define PLAINCONNECTION_H

#include "sys/socket.h"
#include <atomic>
#include <functional>
#include <mutex>
#include <vector>
#include <string>
#include <cstdint>
#include <netdb.h>
#include <unistd.h>
#include "Packet.h"
#include "Utils.h"

typedef std::function<bool()> timeoutCallback;

class PlainConnection
{
private:
    uint8_t rxBuf[4096];
    size_t rxPos = 0;
    size_t rxLen = 0;

public:
    PlainConnection();
    ~PlainConnection();
    int apSock;
    void connectToAp(std::string apAddress);
    void closeSocket();
    timeoutCallback timeoutHandler;
    std::vector<uint8_t> sendPrefixPacket(const std::vector<uint8_t> &prefix, const std::vector<uint8_t> &data);
    std::vector<uint8_t> recvPacket();
    void readExact(uint8_t *dst, size_t size);
    std::vector<uint8_t> readBlock(size_t size);
    // Never waits: what the network does not take now leaves with flush(), the
    // next write or the next read.
    size_t writeBlock(const std::vector<uint8_t> &data);
    // True when nothing is left. A dead link is shut down, for the reader to see.
    bool flush();

private:
    size_t push(const uint8_t *data, size_t size);
    std::mutex outMutex;
    std::vector<uint8_t> left;
    std::atomic<bool> hasLeft{false};
};

#endif