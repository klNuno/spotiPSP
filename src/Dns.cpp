#include "Dns.h"
#include "Utils.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <pspnet_apctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstring>
#ifndef DNS_PORT
#define DNS_PORT 53
#endif
extern "C" int mbedtls_hardware_poll(void*,unsigned char *out,size_t size,size_t *got);
namespace {
constexpr size_t Header=12,NameMax=255;
unsigned two(const uint8_t *p){return p[0]<<8|p[1];}
uint8_t lower(uint8_t c){return c>='A'&&c<='Z'?c+32:c;}
// The name at `at`, unpacked and in small letters. Its length, or 0. A link only
// goes further back than the last one, so no packet can turn in circles.
size_t readName(const uint8_t *p,size_t size,size_t &at,uint8_t (&out)[NameMax]){
    size_t from=at,oldest=at,used=0;bool linked=false;
    for(;;){
        if(from>=size)return 0;
        unsigned n=p[from];
        if(n>=0xc0){
            if(from+1>=size)return 0;
            size_t to=two(p+from)&0x3fff;if(!linked)at=from+2;
            if(to>=oldest)return 0;
            linked=true;from=oldest=to;continue;
        }
        if(n>63||from+1+n>size||used+1+n>NameMax)return 0;
        out[used++]=n;for(unsigned i=1;i<=n;i++)out[used++]=lower(p[from+i]);
        from+=1+n;if(!n){if(!linked)at=from;return used;}
    }
}
}
size_t dnsQuestion(const char *name,uint16_t id,uint8_t *out,size_t room){
    size_t length=strlen(name);if(length&&name[length-1]=='.')length--;
    if(!length||length+2>NameMax||Header+length+2+4>room)return 0;
    memset(out,0,Header);out[0]=id>>8;out[1]=id;out[2]=1;out[5]=1;   // recursion, one question
    size_t label=Header,at=Header+1;
    for(size_t i=0;i<=length;i++){
        if(i<length&&name[i]!='.'){out[at++]=name[i];continue;}
        size_t n=at-label-1;if(!n||n>63)return 0;
        out[label]=n;label=at++;
    }
    out[label]=0;const uint8_t type[]={0,1,0,1};memcpy(out+at,type,4);return at+4;
}
DnsReply dnsReply(const uint8_t *question,size_t asked,const uint8_t *p,size_t size,in_addr &out){
    uint8_t wanted[NameMax],name[NameMax];size_t at=Header,from=Header;
    if(size<Header||asked<Header||memcmp(p,question,2)||(p[2]&0xf8)!=0x80||two(p+4)!=1)return DnsReply::NotOurs;
    size_t length=readName(question,asked,at,wanted);
    if(!length||readName(p,size,from,name)!=length||memcmp(name,wanted,length)||from+4>size||memcmp(p+from,question+at,4))return DnsReply::NotOurs;
    unsigned error=p[3]&15,answers=two(p+6);bool cut=p[2]&2;
    if(error)return error==3?DnsReply::NoSuchName:DnsReply::Failed;
    // Each pass finds the address, or one alias more: they come in any order.
    for(int aliases=0;aliases<9;aliases++){
        bool alias=false;at=from+4;
        for(unsigned i=0;i<answers&&!alias;i++){
            size_t n=readName(p,size,at,name);
            if(!n||at+10>size){cut=true;break;}
            unsigned type=two(p+at),kind=two(p+at+2);size_t data=at+10,next=data+two(p+at+8);
            if(next>size){cut=true;break;}
            at=next;if(kind!=1||n!=length||memcmp(name,wanted,n))continue;
            if(type==1&&next-data==4){memcpy(&out,p+data,4);return DnsReply::Found;}
            if(type==5){
                length=readName(p,size,data,wanted);if(!length||data!=next)return DnsReply::Failed;
                alias=true;
            }
        }
        if(!alias)return cut?DnsReply::Failed:DnsReply::NoSuchName;
    }
    return DnsReply::Failed;
}
int nameServers(in_addr out[2]){
    SceNetApctlInfo first{},second{};int n=0;
    if(sceNetApctlGetInfo(PSP_NET_APCTL_INFO_PRIMDNS,&first)>=0&&inet_aton(first.primaryDns,&out[n])&&out[n].s_addr)n++;
    if(sceNetApctlGetInfo(PSP_NET_APCTL_INFO_SECDNS,&second)>=0&&inet_aton(second.secondaryDns,&out[n])&&out[n].s_addr&&(!n||out[1].s_addr!=out[0].s_addr))n++;
    return n;
}
bool askNameServers(const char *name,in_addr &out){
    static constexpr uint16_t Waits[]={400,400,800,800,1200,1400};
    in_addr servers[2];uint8_t question[Header+NameMax+4],packet[512],luck[4]={};size_t got=0;
    int count=nameServers(servers);
    // Id and port that a stranger can not guess.
    if(!count||mbedtls_hardware_poll(nullptr,luck,sizeof(luck),&got)||got<sizeof(luck))return false;
    size_t size=dnsQuestion(name,two(luck),question,sizeof(question));if(!size)return false;
    int s=socket(AF_INET,SOCK_DGRAM,0);if(s<0)return false;
    fcntl(s,F_SETFL,fcntl(s,F_GETFL,0)|O_NONBLOCK);
    sockaddr_in at{};at.sin_family=AF_INET;
    for(unsigned i=0;i<8;i++){
        at.sin_port=htons(1024+(two(luck+2)+i*7919)%64512);
        if(!bind(s,reinterpret_cast<sockaddr*>(&at),sizeof(at)))break;
    }
    at.sin_port=htons(DNS_PORT);
    bool refused[2]={false,count<2};DnsReply reply=DnsReply::NotOurs;
    for(unsigned i=0;i<6&&reply!=DnsReply::Found&&reply!=DnsReply::NoSuchName&&!(refused[0]&&refused[1])&&network_up();i++){
        at.sin_addr=servers[refused[i%2]?1-i%2:i%2];
        sendto(s,question,size,0,reinterpret_cast<sockaddr*>(&at),sizeof(at));
        // The answer to an earlier try is as good.
        uint64_t began=nowMicros(),most=Waits[i]*1000,waited;
        for(reply=DnsReply::NotOurs;reply==DnsReply::NotOurs&&(waited=nowMicros()-began)<most;){
            fd_set ready;FD_ZERO(&ready);FD_SET(s,&ready);
            timeval limit={time_t((most-waited)/1000000),long((most-waited)%1000000)};
            int come=select(s+1,&ready,nullptr,nullptr,&limit);
            if(come<0)sceKernelDelayThread(10000);
            if(come<=0)continue;
            sockaddr_in from{};socklen_t length=sizeof(from);
            int n=recvfrom(s,packet,sizeof(packet),0,reinterpret_cast<sockaddr*>(&from),&length);
            if(n<0){sceKernelDelayThread(10000);continue;}
            for(int k=0;k<count;k++)if(from.sin_addr.s_addr==servers[k].s_addr&&from.sin_port==at.sin_port){
                reply=dnsReply(question,size,packet,n,out);refused[k]|=reply==DnsReply::Failed;break;
            }
        }
    }
    close(s);return reply==DnsReply::Found;
}
