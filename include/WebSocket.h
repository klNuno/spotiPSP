#pragma once
#include <curl/curl.h>
#include <string>
// 64 at most, from the pool the connections draw their keys from.
bool randomBytes(unsigned char *out,size_t n);
class WebSocket {
    CURL *curl=nullptr;
    std::string input,fragment;
    bool fragmented=false;
    int errors=0;                       // in a row
    bool write(const std::string &data);
    bool sendFrame(unsigned opcode,const std::string &data);
    int closing(const char *reason,int code=0);
public:
    // Why the last call failed.
    std::string failure;
    ~WebSocket();
    bool connect(const std::string &host,const std::string &path);
    bool send(const std::string &data) {return sendFrame(1,data);}
    // 1 = complete message, 0 = would block, -1 = disconnected/protocol error.
    int receive(std::string &message);
};
