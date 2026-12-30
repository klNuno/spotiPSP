#ifdef SPOTIPSP_PSP
#define FD_SETSIZE 256
#endif
#include "Pairing.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <unistd.h>
#include <fcntl.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <cerrno>
#include <cstdio>
#ifdef SPOTIPSP_PSP
#include "Platform.h"
#include "Utils.h"
#include <pspnet.h>
#include <pspnet_inet.h>
#else
#include <chrono>
#endif

#ifdef SPOTIPSP_DEVKIT
#define PAIRING_LOG(...) logLine(__VA_ARGS__)
#else
#define PAIRING_LOG(...) ((void)0)
#endif

namespace sockets {
#ifdef SPOTIPSP_PSP
// Use PSP socket IDs directly. libc's polling select has different descriptor
// bookkeeping and cannot reliably wait for the listening socket in PPSSPP.
int socket(int domain,int type,int protocol){return sceNetInetSocket(domain,type,protocol);}
int close(int fd){return sceNetInetClose(fd);}
int connect(int fd,const sockaddr* addr,socklen_t size){return sceNetInetConnect(fd,addr,size);}
int getsockname(int fd,sockaddr* addr,socklen_t* size){return sceNetInetGetsockname(fd,addr,size);}
int setsockopt(int fd,int level,int option,const void* value,socklen_t size){return sceNetInetSetsockopt(fd,level,option,value,size);}
int bind(int fd,const sockaddr* addr,socklen_t size){return sceNetInetBind(fd,addr,size);}
int listen(int fd,int backlog){return sceNetInetListen(fd,backlog);}
int accept(int fd,sockaddr* addr,socklen_t* size){return sceNetInetAccept(fd,addr,size);}
int recv(int fd,void* data,size_t size,int flags){int n=sceNetInetRecv(fd,data,size,flags);if(n<0)errno=sceNetInetGetErrno();return n;}
int send(int fd,const void* data,size_t size,int flags){return sceNetInetSend(fd,data,size,flags);}
int sendto(int fd,const void* data,size_t size,int flags,const sockaddr* addr,socklen_t length){return sceNetInetSendto(fd,data,size,flags,addr,length);}
int select(int count,fd_set* read,fd_set* write,fd_set* error,timeval* timeout){
    SceNetInetTimeval wait{uint32_t(timeout->tv_sec),uint32_t(timeout->tv_usec)};
    return sceNetInetSelect(count,read,write,error,&wait);
}
#else
using ::socket;using ::close;using ::connect;using ::getsockname;using ::setsockopt;
using ::bind;using ::listen;using ::accept;using ::recv;using ::send;using ::sendto;using ::select;
#endif
}

namespace {
uint64_t milliseconds() {
#ifdef SPOTIPSP_PSP
    return nowMicros() / 1000;
#else
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

bool nonblocking(int socket) {
#ifdef SPOTIPSP_PSP
    int on = 1;
    return sockets::setsockopt(socket, SOL_SOCKET, SO_NONBLOCK, &on, sizeof(on)) == 0;
#else
    int flags = fcntl(socket, F_GETFL);
    return flags >= 0 && fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

// Each address asked for stays in the network's memory for minutes. Half of it
// is left for the login.
bool roomToGreet() {
#ifdef SPOTIPSP_PSP
    SceNetMallocStat memory{};
    return sceNetGetMallocStat(&memory) < 0 || memory.free > memory.pool / 2;
#else
    return true;
#endif
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return value;
}
}

PairingServer::PairingServer(const std::string& deviceId, const std::string& deviceName)
    : protocol(deviceId, deviceName), id(deviceId), name(deviceName) {}

PairingServer::~PairingServer() {
    if (multicast >= 0) { announce(0); sockets::close(multicast); }
    closeClient();
    if (listener >= 0) sockets::close(listener);
}

void PairingServer::closeClient() {
    if (client >= 0) sockets::close(client);
    client = -1;
    request.clear();
}

bool PairingServer::start() {
    int route = sockets::socket(AF_INET, SOCK_DGRAM, 0);
    if (route < 0) return false;
    sockaddr_in remote{};
    remote.sin_family = AF_INET; remote.sin_port = htons(53);
    remote.sin_addr.s_addr = inet_addr("1.1.1.1");
    sockaddr_in local{}; socklen_t size = sizeof(local);
    bool routed = sockets::connect(route, reinterpret_cast<sockaddr*>(&remote), sizeof(remote)) == 0 &&
        sockets::getsockname(route, reinterpret_cast<sockaddr*>(&local), &size) == 0;
    sockets::close(route);
    if (!routed || local.sin_addr.s_addr == htonl(INADDR_ANY)) return false;
    memcpy(ip, &local.sin_addr.s_addr, 4);
    listener = sockets::socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0 || !nonblocking(listener)) return false;
    sockaddr_in bindAddress{}; bindAddress.sin_family = AF_INET;
    bindAddress.sin_addr.s_addr = htonl(INADDR_ANY);
    if (sockets::bind(listener, reinterpret_cast<sockaddr*>(&bindAddress), sizeof(bindAddress)) < 0 ||
        sockets::listen(listener, 2) < 0) return false;
    size = sizeof(bindAddress);
    if (sockets::getsockname(listener, reinterpret_cast<sockaddr*>(&bindAddress), &size) < 0) return false;
    port = ntohs(bindAddress.sin_port);
    PAIRING_LOG("pairing listener fd=%d",listener);

    multicast = sockets::socket(AF_INET, SOCK_DGRAM, 0);
    if (multicast < 0 || !nonblocking(multicast)) return true;
    int on = 1;
    sockets::setsockopt(multicast, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    sockaddr_in multicastBind{}; multicastBind.sin_family = AF_INET;
    multicastBind.sin_port = htons(5353); multicastBind.sin_addr.s_addr = htonl(INADDR_ANY);
    if (sockets::bind(multicast, reinterpret_cast<sockaddr*>(&multicastBind), sizeof(multicastBind)) < 0) return true;
    ip_mreq membership{};
    membership.imr_multiaddr.s_addr = inet_addr("224.0.0.251");
    memcpy(&membership.imr_interface.s_addr, ip, 4);
    // Some emulators cannot join the group. Periodic multicast announcements
    // still allow discovery without receiving the phone's multicast queries.
    sockets::setsockopt(multicast, IPPROTO_IP, IP_ADD_MEMBERSHIP, &membership, sizeof(membership));
    unsigned char ttl = 255;
    sockets::setsockopt(multicast, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl));
    sockets::setsockopt(multicast, IPPROTO_IP, IP_MULTICAST_IF, &membership.imr_interface, sizeof(membership.imr_interface));
    discovery = true;
    announce(120);
    return true;
}

std::string PairingServer::address() const {
    char value[64];
    snprintf(value, sizeof(value), "%u.%u.%u.%u:%u", ip[0], ip[1], ip[2], ip[3], port);
    return value;
}

void PairingServer::announce(uint32_t ttl) {
    if (!discovery) return;
    auto packet = pairingAnnouncement(id, name, port, ip, ttl);
    sockaddr_in target{}; target.sin_family = AF_INET; target.sin_port = htons(5353);
    target.sin_addr.s_addr = inet_addr("224.0.0.251");
    if(sockets::sendto(multicast, packet.data(), packet.size(), 0, reinterpret_cast<sockaddr*>(&target), sizeof(target)) != int(packet.size()))discovery=false;
    announceAt = milliseconds() + 5000;
}

// On WPA2, which only custom firmware gives it, the PSP hears nothing sent to the
// whole network: no mDNS query and no "who has this address?". A device that got
// the announcement could not connect (PSP-3000 with ARK, 2026-12-27). Writing to
// a device makes the PSP ask for its address first, and that teaches it ours.
void PairingServer::greet() {
    if (!discovery || milliseconds() < greetAt) return;
    greetAt = milliseconds() + 20;
    if (neighbour == 254 || !roomToGreet()) {
#ifdef SPOTIPSP_PSP
        SceNetMallocStat memory{}; sceNetGetMallocStat(&memory);
        logLine("pairing greeted %u addresses, network memory free=%d of %d", neighbour, memory.free, memory.pool);
#endif
        neighbour %= 254; greetAt = milliseconds() + 20000;
        return;
    }
    if (++neighbour == ip[3]) return;
    uint8_t address[4] = {ip[0], ip[1], ip[2], neighbour};
    sockaddr_in target{}; target.sin_family = AF_INET; target.sin_port = htons(9);
    memcpy(&target.sin_addr.s_addr, address, 4);
    char nothing = 0;   // port 9 discards it
    sockets::sendto(multicast, &nothing, 1, 0, reinterpret_cast<sockaddr*>(&target), sizeof(target));
}

void PairingServer::respond(int status, const std::string& body) {
    const char* reason = status == 200 ? "OK" : status == 404 ? "Not Found" : status == 413 ? "Payload Too Large" : "Bad Request";
    auto reply = "HTTP/1.1 " + std::to_string(status) + " " + reason +
        "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) +
        "\r\nConnection: close\r\nCache-Control: no-store\r\n\r\n" + body;
    size_t offset = 0;
    uint64_t deadline = milliseconds() + 1000;
    while (offset < reply.size() && milliseconds() < deadline) {
        fd_set ready; FD_ZERO(&ready); FD_SET(client, &ready);
        timeval timeout{0, 50000};
        if (sockets::select(client + 1, nullptr, &ready, nullptr, &timeout) <= 0) continue;
        int sent = sockets::send(client, reply.data() + offset, reply.size() - offset,
#ifdef MSG_NOSIGNAL
                        MSG_NOSIGNAL
#else
                        0
#endif
        );
        if (sent <= 0) break;
        offset += sent;
    }
    closeClient();
}

std::shared_ptr<LoginBlob> PairingServer::readClient() {
    char bytes[2048];
    int count = sockets::recv(client, bytes, sizeof(bytes), 0);
    if (count <= 0) { if (!count || (errno != EAGAIN && errno != EWOULDBLOCK)) closeClient(); return nullptr; }
    request.append(bytes, count);
    const std::string invalid = "{\"status\":102,\"spotifyError\":1,\"statusString\":\"ERROR-BAD-REQUEST\"}";
    auto headerEnd = request.find("\r\n\r\n");
    if ((headerEnd == std::string::npos && request.size() > 4096) ||
        (headerEnd != std::string::npos && headerEnd > 4096) || request.size() > 20480) {
        respond(413, invalid); return nullptr;
    }
    if (headerEnd == std::string::npos) return nullptr;
    size_t lineEnd = request.find("\r\n");
    auto line = request.substr(0, lineEnd);
    auto firstSpace = line.find(' '), lastSpace = line.rfind(' ');
    if (firstSpace == std::string::npos || firstSpace == lastSpace || lastSpace - firstSpace > 1025 ||
        (line.substr(lastSpace + 1) != "HTTP/1.1" && line.substr(lastSpace + 1) != "HTTP/1.0")) {
        respond(400, invalid); return nullptr;
    }
    auto method = line.substr(0, firstSpace), target = line.substr(firstSpace + 1, lastSpace - firstSpace - 1);
    size_t length = 0; bool hasLength = false;
    size_t cursor = lineEnd + 2;
    while (cursor < headerEnd) {
        size_t end = request.find("\r\n", cursor);
        auto header = request.substr(cursor, end - cursor);
        auto colon = header.find(':');
        if (colon == std::string::npos) { respond(400, invalid); return nullptr; }
        auto key = lower(header.substr(0, colon));
        if (key == "transfer-encoding") { respond(400, invalid); return nullptr; }
        if (key == "content-length") {
            auto value = header.substr(colon + 1);
            size_t start = value.find_first_not_of(" \t");
            if (hasLength || start == std::string::npos) { respond(400, invalid); return nullptr; }
            hasLength = true;
            for (size_t i = start; i < value.size(); ++i) {
                if (value[i] < '0' || value[i] > '9') { respond(400, invalid); return nullptr; }
                length = length * 10 + value[i] - '0';
                if (length > 16384) { respond(413, invalid); return nullptr; }
            }
        }
        cursor = end + 2;
    }
    if ((method != "GET" && method != "POST") || (method == "POST" && !hasLength) || (method == "GET" && length)) {
        respond(400, invalid); return nullptr;
    }
    if (request.size() < headerEnd + 4 + length) return nullptr;
    auto result = protocol.handle(method, target, request.substr(headerEnd + 4, length));
    respond(result.status, result.body);
    return result.credentials;
}

std::shared_ptr<LoginBlob> PairingServer::poll() {
    if (client >= 0 && milliseconds() >= clientDeadline) closeClient();
    if (discovery && milliseconds() >= announceAt) announce(120);
    greet();
    fd_set ready; FD_ZERO(&ready); FD_SET(listener, &ready);
    int largest = listener;
    if (multicast >= 0) { FD_SET(multicast, &ready); largest = std::max(largest, multicast); }
    if (client >= 0) { FD_SET(client, &ready); largest = std::max(largest, client); }
    timeval timeout{0,
#ifdef SPOTIPSP_PSP
        0
#else
        10000
#endif
    };
    int selected=sockets::select(largest + 1, &ready, nullptr, nullptr, &timeout);
    if(selected<0){PAIRING_LOG("pairing select failed errno=%d",errno);return nullptr;}
    if(!selected){
#ifdef SPOTIPSP_PSP
        sceKernelDelayThread(10000);
#endif
        return nullptr;
    }
    if (multicast >= 0 && FD_ISSET(multicast, &ready)) {
        char bytes[1500]; int count = sockets::recv(multicast, bytes, sizeof(bytes), 0);
        if (count > 12 && !(uint8_t(bytes[2]) & 0x80) && milliseconds() >= replyAt) {
            std::string query(bytes, count);
            if (query.find("_spotify-connect") != std::string::npos || query.find("spotipsp-") != std::string::npos) {
                announce(120); replyAt = milliseconds() + 100;
            }
        }
    }
    if (FD_ISSET(listener, &ready)) {
        sockaddr_in peer{};socklen_t size=sizeof(peer);
        int accepted = sockets::accept(listener, reinterpret_cast<sockaddr*>(&peer), &size);
        PAIRING_LOG("pairing accept fd=%d errno=%d",accepted,errno);
        if (accepted >= 0) {
            if (client < 0 && nonblocking(accepted)) {
                client = accepted; request.clear(); clientDeadline = milliseconds() + 4000;
            } else sockets::close(accepted);
        }
    }
    if (client >= 0 && FD_ISSET(client, &ready)) return readClient();
    return nullptr;
}
