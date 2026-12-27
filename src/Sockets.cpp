#include "Sockets.h"
#include "Utils.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <pspnet_resolver.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#ifndef CONNECT_TRY_MS
#define CONNECT_TRY_MS 3000
#endif
// Four attempts: the twelve seconds curl and cspot had for one.
static constexpr int ConnectTries=4;
static constexpr uint64_t NameAge=600ULL*1000000;
static constexpr size_t NamesMax=32;
struct KnownName{in_addr address;uint64_t at;};
static std::mutex namesMutex;
static std::map<std::string,KnownName> names;
static std::atomic<unsigned> retries{0};
unsigned takeRetries(){return retries.exchange(0);}

bool resolveName(const char *name,in_addr &out){
    if(inet_aton(name,&out))return true;
    uint64_t began=nowMicros();
    {
        std::lock_guard<std::mutex> g(namesMutex);
        auto known=names.find(name);
        if(known!=names.end()&&known->second.at&&began-known->second.at<NameAge){out=known->second.address;return true;}
    }
    // The SDK wrote every answer to one address shared by all threads.
    in_addr found{};int id=-1;char work[1024];
    int r=sceNetResolverCreate(&id,work,sizeof(work));
    if(r>=0){r=sceNetResolverStartNtoA(id,name,&found,2,3);sceNetResolverDelete(id);}
    unsigned ms=unsigned((nowMicros()-began)/1000);
    std::lock_guard<std::mutex> g(namesMutex);
    auto known=names.find(name);
    if(r<0){
        logLine("name %s: error %08x after %u ms%s",name,unsigned(r),ms,known==names.end()?"":", old address used");
        if(known==names.end())return false;
        out=known->second.address;return true;
    }
    if(ms>500)logLine("name %s: %u ms",name,ms);
    if(known==names.end()&&names.size()>=NamesMax)names.clear();
    names[name]={found,nowMicros()};out=found;return true;
}
// Asked for again next time, and still there if nobody answers.
static void doubt(const in_addr &address){
    std::lock_guard<std::mutex> g(namesMutex);
    for(auto &n:names)if(n.second.address.s_addr==address.s_addr)n.second.at=0;
}

int openSocket(const sockaddr_in &to){
    uint64_t began=nowMicros();
    for(int attempt=1;attempt<=ConnectTries&&network_up();attempt++){
        int s=socket(AF_INET,SOCK_STREAM,0);
        if(s<0){logLine("no socket left, errno=%d",errno);return -1;}
        fcntl(s,F_SETFL,fcntl(s,F_GETFL,0)|O_NONBLOCK);
        int error=0;
        if(connect(s,reinterpret_cast<const sockaddr*>(&to),sizeof(to))<0){
            error=errno;
            if(error==EINPROGRESS||error==EAGAIN||error==EALREADY){
                fd_set ready;FD_ZERO(&ready);FD_SET(s,&ready);
                timeval limit={CONNECT_TRY_MS/1000,(CONNECT_TRY_MS%1000)*1000};
                error=ETIMEDOUT;
                if(select(s+1,nullptr,&ready,nullptr,&limit)>0){
                    socklen_t size=sizeof(error);
                    if(getsockopt(s,SOL_SOCKET,SO_ERROR,&error,&size)<0)error=errno;
                }
            }
        }
        unsigned ms=unsigned((nowMicros()-began)/1000);
        if(!error){
            if(ms>1000)logLine("connection open at attempt %d, %u ms",attempt,ms);
            return s;
        }
        close(s);
        if(error!=ETIMEDOUT){logLine("connection refused, errno=%d after %u ms",error,ms);break;}
        retries++;
    }
    logLine("no connection after %u ms",unsigned((nowMicros()-began)/1000));
    doubt(to.sin_addr);return -1;
}
// For cspot. Its reads and writes block.
int spotipsp_connect(const char *host,int port){
    sockaddr_in to{};to.sin_family=AF_INET;to.sin_port=htons(port);
    if(!resolveName(host,to.sin_addr))return -1;
    int s=openSocket(to);
    if(s>=0)fcntl(s,F_SETFL,fcntl(s,F_GETFL,0)&~O_NONBLOCK);
    return s;
}

extern "C" {
// curl asks through this. It copies the answer at once: eight threads can.
struct hostent *__wrap_gethostbyname(const char *name){
    static struct Answer{hostent entry;in_addr address;char *list[2];char *aliases[1];} answers[8];
    static std::atomic<unsigned> next{0};
    in_addr found;if(!resolveName(name,found))return nullptr;
    auto &a=answers[next++%8];
    a.address=found;a.list[0]=reinterpret_cast<char*>(&a.address);a.list[1]=nullptr;a.aliases[0]=nullptr;
    a.entry.h_name=const_cast<char*>(name);a.entry.h_aliases=a.aliases;a.entry.h_addrtype=AF_INET;
    a.entry.h_length=sizeof(in_addr);a.entry.h_addr_list=a.list;
    return &a.entry;
}
// The select() of the SDK asks the stack every tenth of a millisecond until
// something comes. Each request that waited took the processor from the very
// threads that receive its answer. This one asks less and less often.
int __real_select(int n,fd_set *in,fd_set *out,fd_set *bad,timeval *limit);
int __wrap_select(int n,fd_set *in,fd_set *out,fd_set *bad,timeval *limit){
    fd_set wantIn,wantOut,wantBad;
    if(in)wantIn=*in;if(out)wantOut=*out;if(bad)wantBad=*bad;
    uint64_t began=nowMicros(),most=limit?uint64_t(limit->tv_sec)*1000000+limit->tv_usec:~0ULL;
    for(;;){
        timeval now={0,0};int ready=__real_select(n,in,out,bad,&now);
        uint64_t waited=nowMicros()-began;
        if(ready||waited>=most)return ready;
        uint64_t pause=socketPause(waited);
        sceKernelDelayThread(SceUInt(pause<most-waited?pause:most-waited));
        if(in)*in=wantIn;if(out)*out=wantOut;if(bad)*bad=wantBad;
    }
}
}
