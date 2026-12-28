#pragma once
#include <string>
struct ApiResult { long status=200; std::string body; bool ok() const {return status==200;} };
struct API {
    static inline std::string cluster;
    static inline int puts=0;
    bool has_token(){return true;}
    std::string access_token(){return "t";}
    ApiResult connect_state(const std::string&,const std::string&,const std::string&,const std::string&){puts++;return {200,cluster};}
};
