#include "ShannonConnection.h"
#include <stdexcept>
#include <mutex>
#include <sys/socket.h>
#include "Logger.h"

ShannonConnection::ShannonConnection()
{
}

ShannonConnection::~ShannonConnection()
{
}

void ShannonConnection::wrapConnection(std::shared_ptr<PlainConnection> conn, std::vector<uint8_t> &sendKey, std::vector<uint8_t> &recvKey)
{
    this->conn = conn;

    this->sendCipher = std::make_unique<Shannon>();
    this->recvCipher = std::make_unique<Shannon>();

    // Set keys
    this->sendCipher->key(sendKey);
    this->recvCipher->key(recvKey);

    // Set initial nonce
    this->sendCipher->nonce(0);
    this->recvCipher->nonce(0);
}

// VITA PATCH: a failed write used to throw with writeMutex still locked. The
// next ping reply then blocked the recv thread for good (Spotify silent until
// the app restarts), and a throw on the player thread went through libvorbis
// and aborted. Now a failed write shuts the socket down and returns: the recv
// thread sees the closed link and reconnects, and the reconnect fails pending
// chunks, which their readers ask for again.
void ShannonConnection::sendPacket(uint8_t cmd, std::vector<uint8_t> &data)
{
    std::lock_guard<WrappedMutex> guard(this->writeMutex);
    const size_t bodySize = data.size();
    std::vector<uint8_t> frame(3 + bodySize + MAC_SIZE);
    frame[0] = cmd;
    frame[1] = uint8_t((bodySize >> 8) & 0xff);
    frame[2] = uint8_t(bodySize & 0xff);
    if (bodySize > 0) memcpy(frame.data() + 3, data.data(), bodySize);

    // Shannon encrypt the header + payload and append the MAC in one buffer
    this->sendCipher->encrypt(frame.data(), 3 + bodySize);
    this->sendCipher->finish(frame.data() + 3 + bodySize, MAC_SIZE);

    // Update the nonce
    this->sendNonce += 1;
    this->sendCipher->nonce(this->sendNonce);

    // In one write: Nagle is off, so each one is a packet on the Wi-Fi.
    try
    {
        this->conn->writeBlock(frame);
    }
    catch (const std::exception &e)
    {
        CSPOT_LOG(error, "Shannon write failed (%s), dropping the link", e.what());
        if (this->conn->apSock >= 0)
        {
            shutdown(this->conn->apSock, SHUT_RDWR);
        }
    }
}

std::unique_ptr<Packet> ShannonConnection::recvPacket()
{
    std::lock_guard<WrappedMutex> guard(this->readMutex);
    // Receive 3 bytes, cmd + uint16 size
    uint8_t hdr[3];
    this->conn->readExact(hdr, 3);
    this->recvCipher->decrypt(hdr, 3);

    uint16_t readSize = uint16_t((uint16_t(hdr[1]) << 8) | hdr[2]);
    std::vector<uint8_t> packetData(readSize);

    // Read and decode if the packet has an actual body
    if (readSize > 0)
    {
        this->conn->readExact(packetData.data(), readSize);
        this->recvCipher->decrypt(packetData.data(), readSize);
    }

    // Read and verify MAC without heap allocations
    uint8_t mac[MAC_SIZE];
    this->conn->readExact(mac, MAC_SIZE);

    uint8_t mac2[MAC_SIZE];
    this->recvCipher->finish(mac2, MAC_SIZE);

    if (memcmp(mac, mac2, MAC_SIZE) != 0)
    {
        // VITA PATCH: a MAC mismatch means the stream cipher is desynced and
        // every subsequent read is garbage. The upstream code only logged and
        // kept reading, which spun this thread in a tight error loop (and on
        // the Vita starved the GUI thread mid-GPU-frame, wedging the whole
        // console). Throw instead: MercuryManager already catches
        // runtime_error from recvPacket and runs its reconnection path, which
        // rebuilds the session with fresh Shannon keys and resubscribes.
        CSPOT_LOG(error, "Shannon read: Mac doesn't match, resetting connection");
        throw std::runtime_error("shannon mac mismatch");
    }

    // Update the nonce
    this->recvNonce += 1;
    this->recvCipher->nonce(this->recvNonce);

    // hdr[0] == cmd
    return std::make_unique<Packet>(hdr[0], std::move(packetData));
}
