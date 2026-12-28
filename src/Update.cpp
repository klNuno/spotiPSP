#include "Update.h"
#include "NetWorker.h"
#include "Utils.h"
#include <cctype>

int Update::compare(const std::string &a,const std::string &b){
    size_t i=0,j=0;auto part=[](const std::string &s,size_t &at){
        while(at<s.size()&&!isdigit(static_cast<unsigned char>(s[at])))at++;
        int n=0;while(at<s.size()&&isdigit(static_cast<unsigned char>(s[at])))n=n>99999?n:n*10+s[at]-'0',at++;
        return n;
    };
    for(int k=0;k<4;k++){int x=part(a,i),y=part(b,j);if(x!=y)return x-y;}
    return 0;
}
std::string Update::versionOf(const std::string &location){
    static const std::string tag="/releases/tag/";auto at=location.find(tag);if(at==std::string::npos)return "";
    auto v=location.substr(at+tag.size());
    if(v.empty()||v.size()>24)return "";
    for(unsigned char c:v)if(!isalnum(c)&&c!='.'&&c!='-')return "";
    return v[0]=='v'||v[0]=='V'?v.substr(1):v;
}
void Update::ask(){
    if(at==Asking)return;
    at=Asking;
    net.post([this]{
        auto to=redirect_of("https://github.com/klNuno/spotiPSP/releases/latest");auto v=versionOf(to);
        logLine("latest release: %s",to.empty()?"no answer":v.empty()?"none":v.c_str());
        net.deliver([this,v,ok=!to.empty()]{
            at=!ok?Failed:!v.empty()&&compare(v,SPOTIPSP_VERSION)>0?Newer:Latest;if(at==Newer)found=v;
        });
    },false,[this]{at=Failed;});
}
