
#include "PlainConnection.h"
#include <cstring>
#include <netinet/tcp.h>
#include <errno.h>
#include <atomic>
#include <stdexcept>
#include <sys/select.h>
#include "Logger.h"

// Vita changes to cspot's PlainConnection: with the network gone, upstream
// walked an uninitialised addrinfo list after a failed getaddrinfo (crash on
// every reconnect attempt and at boot), spun on a closed socket (recv returns
// 0 at once, errno kept a stale EAGAIN), and added a -1 read count to the
// unsigned index. Every failure now throws, which MercuryManager::reconnect and
// start_cspot turn into a retry after a pause.

// A packet bigger than this is a desynced stream, not a real packet.
#define MAX_PACKET_SIZE (4 * 1024 * 1024)
// Without a timeout handler (handshake, login), give up after this many
// socket timeouts of 3 s.
#define MAX_BARE_TIMEOUTS 5

// Spotivita devkit ("netdrop write"): the next write fails, as a send on a
// dead Wi-Fi link does.
static std::atomic<bool> failNextWrite{false};
void spotivita_fail_next_write() { failNextWrite = true; }

PlainConnection::PlainConnection()
{
	this->apSock = -1;
};

PlainConnection::~PlainConnection()
{
    closeSocket();
};

void PlainConnection::connectToAp(std::string apAddress)
{
    std::string host = apAddress.substr(0, apAddress.find(':'));
    int port = std::stoi(apAddress.substr(apAddress.find(':') + 1));
    hostent *entry = gethostbyname(host.c_str());
    if (!entry || !entry->h_addr) throw std::runtime_error("AP DNS failed");
    sockaddr_in addr{};
    addr.sin_family = AF_INET; addr.sin_port = htons(port);
    memcpy(&addr.sin_addr, entry->h_addr, 4);
    apSock = socket(AF_INET, SOCK_STREAM, 0);
    if (apSock < 0 || connect(apSock, (sockaddr *)&addr, sizeof(addr)) < 0) {
        closeSocket(); throw std::runtime_error("AP connection failed");
    }
    // PSP socket timeouts are a 32-bit count of microseconds, not timeval.
    int timeout=3000000;
    setsockopt(apSock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(apSock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    int flag = 1;
    setsockopt(apSock, IPPROTO_TCP, TCP_NODELAY, &flag, sizeof(flag));
    CSPOT_LOG(debug, "Connected to spotify server");
}

std::vector<uint8_t> PlainConnection::recvPacket()
{
    // Read packet size
    auto sizeData = readBlock(4);
    uint32_t packetSize = ntohl(extract<uint32_t>(sizeData, 0));
    if (packetSize < 4 || packetSize > MAX_PACKET_SIZE)
    {
        throw std::runtime_error("Bad packet size");
    }

    // Read actual data
    auto data = readBlock(packetSize - 4);
    sizeData.insert(sizeData.end(), data.begin(), data.end());

    return sizeData;
}

std::vector<uint8_t> PlainConnection::sendPrefixPacket(const std::vector<uint8_t> &prefix, const std::vector<uint8_t> &data)
{
    // Calculate full packet length
    uint32_t actualSize = prefix.size() + data.size() + sizeof(uint32_t);

    // Packet structure [PREFIX] + [SIZE] +  [DATA]
    auto sizeRaw = pack<uint32_t>(htonl(actualSize));
    sizeRaw.insert(sizeRaw.begin(), prefix.begin(), prefix.end());
    sizeRaw.insert(sizeRaw.end(), data.begin(), data.end());

    // Actually write it to the server
    writeBlock(sizeRaw);

    return sizeRaw;
}

// A socket timeout (3 s): true when the caller should give up.
static bool timedOut(const timeoutCallback &handler, int &bareTimeouts)
{
    if (handler)
    {
        return handler();
    }
    return ++bareTimeouts >= MAX_BARE_TIMEOUTS;
}

std::vector<uint8_t> PlainConnection::readBlock(size_t size)
{
    std::vector<uint8_t> buf(size);
    size_t idx = 0;
    int retries = 0;
    int bareTimeouts = 0;

    while (idx < size)
    {
        if (this->apSock < 0)
        {
            throw std::runtime_error("Reconnection required");
        }
        fd_set ready;FD_ZERO(&ready);FD_SET(apSock,&ready);timeval wait{3,0};
        int selected=select(apSock+1,&ready,nullptr,nullptr,&wait);
        if(selected==0){if(timedOut(timeoutHandler,bareTimeouts))throw std::runtime_error("Read timeout");continue;}
        if(selected<0){if(errno==EINTR)continue;throw std::runtime_error("Socket select failed");}
        ssize_t n = recv(this->apSock, &buf[idx], size - idx, 0);
        if (n > 0)
        {
            idx += static_cast<size_t>(n);
            continue;
        }
        if (n == 0)
        {
            CSPOT_LOG(error, "Connection closed by the server");
            throw std::runtime_error("Reconnection required");
        }
        switch (errno)
        {
        case EAGAIN:
        case ETIMEDOUT:
            usleep(1000);
            break;
        case EINTR:
            break;
        default:
            CSPOT_LOG(error, "recv failed, errno %d", errno);
            if (retries++ > 4) throw std::runtime_error("Error in read");
            usleep(100 * 1000);
        }
    }
    return buf;
}

size_t PlainConnection::writeBlock(const std::vector<uint8_t> &data)
{
    size_t idx = 0;
    int retries = 0;
    int bareTimeouts = 0;

    if (failNextWrite.exchange(false))
    {
        throw std::runtime_error("Error in write (devkit)");
    }
    while (idx < data.size())
    {
        if (this->apSock < 0)
        {
            throw std::runtime_error("Reconnection required");
        }
        ssize_t n = send(this->apSock, &data[idx], data.size() - idx < 64 ? data.size() - idx : 64, 0);
        if (n > 0)
        {
            idx += static_cast<size_t>(n);
            continue;
        }
        if (n == 0)
        {
            usleep(100 * 1000);   // nothing sent and no error: do not spin
        }
        switch (n == 0 ? EAGAIN : errno)
        {
        case EAGAIN:
        case ETIMEDOUT:
            if (timedOut(timeoutHandler, bareTimeouts))
            {
                throw std::runtime_error("Reconnection required");
            }
            break;
        case EINTR:
            break;
        default:
            CSPOT_LOG(error, "send failed, errno %d", errno);
            if (retries++ > 4) throw std::runtime_error("Error in write");
            usleep(100 * 1000);
        }
    }

    return data.size();
}

void PlainConnection::closeSocket()
{
	if (this->apSock < 0) return;

	CSPOT_LOG(info, "Closing socket...");
	shutdown(this->apSock, SHUT_RDWR);
	close(this->apSock);
	this->apSock = -1;
}
