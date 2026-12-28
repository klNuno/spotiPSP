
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
// waits of 3 s.
#define MAX_BARE_TIMEOUTS 5
#define READ_WAIT_MS 3000
// With one, it is asked this often: it knows since when an answer is due.
#define HANDLER_WAIT_MS 1000
// What a link that takes nothing may hold before it counts as dead: a dozen
// queues of a hundred songs.
#define MAX_LEFT (128 * 1024)

// Spotivita devkit ("netdrop write"): the next write fails, as a send on a
// dead Wi-Fi link does.
static std::atomic<bool> failNextWrite{false};
void spotivita_fail_next_write() { failNextWrite = true; }

// Sockets.cpp: name, several attempts, and a socket that never blocks.
int spotipsp_connect(const char *host, int port);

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
    rxPos = 0;
    rxLen = 0;
    std::string host = apAddress.substr(0, apAddress.find(':'));
    int port = std::stoi(apAddress.substr(apAddress.find(':') + 1));
    apSock = spotipsp_connect(host.c_str(), port);
    if (apSock < 0) throw std::runtime_error("AP connection failed");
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

// A socket timeout: true when the caller should give up.
static bool timedOut(const timeoutCallback &handler, int &bareTimeouts)
{
    if (handler)
    {
        return handler();
    }
    return ++bareTimeouts >= MAX_BARE_TIMEOUTS;
}

void PlainConnection::readExact(uint8_t *dst, size_t size)
{
    size_t idx = 0;
    if (rxPos < rxLen)
    {
        size_t avail = rxLen - rxPos;
        size_t take = avail < size ? avail : size;
        memcpy(dst, rxBuf + rxPos, take);
        rxPos += take;
        idx += take;
        if (rxPos == rxLen) rxPos = rxLen = 0;
    }

    int retries = 0;
    int bareTimeouts = 0;
    int waited = 0;

    while (idx < size)
    {
        if (this->apSock < 0)
        {
            throw std::runtime_error("Reconnection required");
        }
        const int silence=timeoutHandler?HANDLER_WAIT_MS:READ_WAIT_MS;
        int most=hasLeft&&!flush()?50:silence;
        fd_set ready;FD_ZERO(&ready);FD_SET(apSock,&ready);timeval wait{most/1000,most%1000*1000};
        int selected=select(apSock+1,&ready,nullptr,nullptr,&wait);
        if(selected==0){
            if((waited+=most)<silence)continue;
            waited=0;if(timedOut(timeoutHandler,bareTimeouts))throw std::runtime_error("Read timeout");
            continue;
        }
        if(selected<0){if(errno==EINTR)continue;throw std::runtime_error("Socket select failed");}
        const bool direct = (size - idx) >= sizeof(rxBuf);
        ssize_t n = direct
            ? recv(this->apSock, dst + idx, size - idx, 0)
            : recv(this->apSock, rxBuf, sizeof(rxBuf), 0);
        if (n > 0)
        {
            size_t got = static_cast<size_t>(n);
            if (direct)
            {
                idx += got;
            }
            else
            {
                size_t need = size - idx;
                size_t take = got < need ? got : need;
                memcpy(dst + idx, rxBuf, take);
                idx += take;
                if (take < got)
                {
                    rxPos = take;
                    rxLen = got;
                }
            }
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
}

std::vector<uint8_t> PlainConnection::readBlock(size_t size)
{
    std::vector<uint8_t> buf(size);
    readExact(buf.data(), size);
    return buf;
}

// Upstream waited here, 64 bytes at a time, on the thread that answers the
// buttons: while the Wi-Fi stalled each press held the next ones back.
size_t PlainConnection::writeBlock(const std::vector<uint8_t> &data)
{
    std::lock_guard<std::mutex> guard(outMutex);
    if (failNextWrite.exchange(false))
    {
        throw std::runtime_error("Error in write (devkit)");
    }
    if (left.size() + data.size() > MAX_LEFT)
    {
        throw std::runtime_error("Nothing goes out any more");
    }
    // In order: behind what is left from before.
    size_t sent = left.empty() ? push(data.data(), data.size()) : 0;
    left.insert(left.end(), data.begin() + sent, data.end());
    hasLeft = !left.empty();
    return data.size();
}

bool PlainConnection::flush()
{
    if (!hasLeft) return true;
    std::lock_guard<std::mutex> guard(outMutex);
    try
    {
        left.erase(left.begin(), left.begin() + push(left.data(), left.size()));
    }
    catch (const std::exception &)
    {
        left.clear();
        if (this->apSock >= 0) shutdown(this->apSock, SHUT_RDWR);
    }
    hasLeft = !left.empty();
    return !hasLeft;
}

// What the network takes right now.
size_t PlainConnection::push(const uint8_t *data, size_t size)
{
    size_t idx = 0;
    while (idx < size)
    {
        if (this->apSock < 0)
        {
            throw std::runtime_error("Reconnection required");
        }
        ssize_t n = send(this->apSock, data + idx, size - idx, 0);
        if (n > 0)
        {
            idx += static_cast<size_t>(n);
            continue;
        }
        if (n == 0 || errno == EAGAIN || errno == EWOULDBLOCK || errno == ETIMEDOUT || errno == ENOBUFS) break;
        if (errno == EINTR) continue;
        CSPOT_LOG(error, "send failed, errno %d", errno);
        throw std::runtime_error("Error in write");
    }
    return idx;
}

void PlainConnection::closeSocket()
{
	rxPos = 0;
	rxLen = 0;
	if (this->apSock < 0) return;

	CSPOT_LOG(info, "Closing socket...");
	shutdown(this->apSock, SHUT_RDWR);
	close(this->apSock);
	this->apSock = -1;
}
