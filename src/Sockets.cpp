#include "Sockets.h"
#include "Dns.h"
#include "Utils.h"
#include <TaskPriority.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <pthread.h>
#include <pspnet_inet.h>
#include <pspnet_resolver.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#ifndef CONNECT_TRY_MS
#define CONNECT_TRY_MS 3000
#endif
#ifndef FIRMWARE_NAME_MS
#define FIRMWARE_NAME_MS 3000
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
static std::atomic<int> highest{0};
int highestSocket(){return highest;}

// The firmware's lookup sometimes never returns, whatever limit it is given:
// about one in 15 on a PSP-3000, says Tilefinch. Another thread then stops it.
namespace {
struct Lookup{int id;bool over;std::mutex mutex;std::condition_variable ended;};
void *stopLate(void *p){
    auto &l=*static_cast<Lookup*>(p);setTaskPriority(TaskPriority::Network);
    std::unique_lock<std::mutex> g(l.mutex);
    for(int ms=FIRMWARE_NAME_MS;!l.ended.wait_for(g,std::chrono::milliseconds(ms),[&]{return l.over;});ms=500)sceNetResolverStop(l.id);
    return nullptr;
}
int askFirmware(const char *name,in_addr &found){
    Lookup l;l.id=-1;l.over=false;char work[1024];
    int r=sceNetResolverCreate(&l.id,work,sizeof(work));if(r<0)return r;
    pthread_t guard;pthread_attr_t small;pthread_attr_init(&small);pthread_attr_setstacksize(&small,16*1024);
    if(pthread_create(&guard,&small,stopLate,&l))r=-1;   // never without it
    else{
        r=sceNetResolverStartNtoA(l.id,name,&found,2,3);
        {std::lock_guard<std::mutex> g(l.mutex);l.over=true;}
        l.ended.notify_one();pthread_join(guard,nullptr);
    }
    pthread_attr_destroy(&small);sceNetResolverDelete(l.id);return r;
}
}
bool resolveName(const char *name,in_addr &out){
    if(inet_aton(name,&out))return true;
    uint64_t began=nowMicros();
    {
        std::lock_guard<std::mutex> g(namesMutex);
        auto known=names.find(name);
        if(known!=names.end()&&known->second.at&&began-known->second.at<NameAge){out=known->second.address;return true;}
    }
    in_addr found{};int r=0;bool ours=askNameServers(name,found);
    if(!ours)r=network_up()?askFirmware(name,found):-1;
    unsigned ms=unsigned((nowMicros()-began)/1000);
    std::lock_guard<std::mutex> g(namesMutex);
    auto known=names.find(name);
    if(r<0){
        logLine("name %s: error %08x after %u ms%s",name,unsigned(r),ms,known==names.end()?"":", old address used");
        if(known==names.end())return false;
        // Good for another minute: a lookup nobody answers takes seconds.
        known->second.at=nowMicros()-NameAge+60000000ULL;
        out=known->second.address;return true;
    }
    if(ms>500||!ours)logLine("name %s: %u ms%s",name,ms,ours?"":", from the firmware");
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
// For cspot, which waits by itself: a write must never hold the buttons.
int spotipsp_connect(const char *host,int port){
    sockaddr_in to{};to.sin_family=AF_INET;to.sin_port=htons(port);
    if(!resolveName(host,to.sin_addr))return -1;
    return openSocket(to);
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
// The select() of the SDK has two faults. It asks the stack every tenth of a
// millisecond until something comes: each request that waited took the processor
// from the very threads that receive its answer. And it puts the firmware's own
// socket numbers, up to 255, in sets of 64 bits: from 64 on it writes beside
// them. This one names the sockets it asks for, less and less often.
// The descriptors of libcglue (fdman.h, not installed), as SDK v20260901 has them.
struct Descriptor{uint32_t id,flags,users;char *file;uint8_t type;};
extern Descriptor *__descriptormap[];
int __wrap_select(int n,fd_set *in,fd_set *out,fd_set *bad,timeval *limit){
    SceNetInetPollfd asked[FD_SETSIZE];int mine[FD_SETSIZE],count=0;
    if(n<0||n>FD_SETSIZE||(limit&&limit->tv_sec<0)){errno=EINVAL;return -1;}
    for(int fd=0;fd<n;fd++){
        int events=(in&&FD_ISSET(fd,in)?SCE_NET_INET_POLLIN:0)|(out&&FD_ISSET(fd,out)?SCE_NET_INET_POLLOUT:0)|(bad&&FD_ISSET(fd,bad)?SCE_NET_INET_POLLPRI:0);
        if(!events)continue;
        auto d=__descriptormap[fd];if(!d||d->type!=3){errno=EBADF;return -1;}
        if(int(d->id)>highest)highest=int(d->id);
        asked[count]={int(d->id),short(events),0};mine[count++]=fd;
    }
    uint64_t began=nowMicros(),most=limit?uint64_t(limit->tv_sec)*1000000+limit->tv_usec:~0ULL;
    for(;;){
        int answers=count?sceNetInetPoll(asked,count,0):0,ready=0;
        if(answers<0){errno=sceNetInetGetErrno();return -1;}
        uint64_t waited=nowMicros()-began;
        if(answers||waited>=most){
            for(int i=0;i<count;i++)if(asked[i].revents&SCE_NET_INET_POLLNVAL){errno=EBADF;return -1;}
            // A broken connection is ready: the next call on it says why.
            constexpr int Broken=SCE_NET_INET_POLLERR|SCE_NET_INET_POLLHUP;
            struct{fd_set *set;int event,come;} sets[]={{in,SCE_NET_INET_POLLIN,SCE_NET_INET_POLLIN|Broken},{out,SCE_NET_INET_POLLOUT,SCE_NET_INET_POLLOUT|Broken},{bad,SCE_NET_INET_POLLPRI,SCE_NET_INET_POLLPRI}};
            for(auto &s:sets)for(int i=0;i<count;i++)ready+=asked[i].events&s.event&&asked[i].revents&s.come;
            if(ready||waited>=most){
                for(auto &s:sets)if(s.set){
                    FD_ZERO(s.set);
                    for(int i=0;i<count;i++)if(asked[i].events&s.event&&asked[i].revents&s.come)FD_SET(mine[i],s.set);
                }
                return ready;
            }
        }
        uint64_t pause=socketPause(waited);
        sceKernelDelayThread(SceUInt(pause<most-waited?pause:most-waited));
    }
}
}
