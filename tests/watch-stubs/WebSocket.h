#pragma once
#include "Platform.h"
#include <functional>
#include <string>
#include <vector>
struct Dealer {
    static inline std::vector<std::string> hosts,sent;
    static inline std::function<bool()> answers;                 // to a connection
    static inline std::function<int(std::string&)> says;
};
struct WebSocket {
    std::string failure="read error (56)";
    bool connect(const std::string &host,const std::string&){Dealer::hosts.push_back(host);return Dealer::answers();}
    bool send(const std::string &data){Dealer::sent.push_back(data);return true;}
    int receive(std::string &message){return Dealer::says(message);}
};
