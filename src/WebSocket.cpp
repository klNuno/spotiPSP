#include "WebSocket.h"
#include "Utils.h"
#include <mbedtls/base64.h>
#include <mbedtls/entropy.h>
#include <mbedtls/sha1.h>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <mutex>
namespace {
bool randomBytes(unsigned char *out,size_t n){
    struct Entropy{mbedtls_entropy_context ctx;Entropy(){mbedtls_entropy_init(&ctx);}~Entropy(){mbedtls_entropy_free(&ctx);}};
    static std::mutex m;static Entropy e;
    std::lock_guard<std::mutex> g(m);
    return mbedtls_entropy_func(&e.ctx,out,n)==0;
}
std::string base64(const unsigned char *p,size_t n){unsigned char out[128];size_t len=0;mbedtls_base64_encode(out,sizeof(out),&len,p,n);return std::string((char*)out,len);}
constexpr size_t MAX_MESSAGE=512*1024;
}
WebSocket::~WebSocket(){if(curl)curl_easy_cleanup(curl);}
bool WebSocket::write(const std::string &s){
    size_t at=0;uint64_t start=nowMicros();
    while(at<s.size()){
        size_t n=0;auto r=curl_easy_send(curl,s.data()+at,s.size()-at,&n);
        if(r==CURLE_AGAIN){if(nowMicros()-start>10000000)return false;sceKernelDelayThread(10000);continue;}
        if(r!=CURLE_OK||n==0)return false;at+=n;
    }return true;
}
bool WebSocket::connect(const std::string &host,const std::string &path){
    curl=curl_easy_init();if(!curl)return false;curl_apply_tls(curl);
    std::string url="https://"+host;
#ifdef SPOTIPSP_DEVKIT
    url=served(url.c_str());
#endif
    curl_easy_setopt(curl,CURLOPT_URL,url.c_str());curl_easy_setopt(curl,CURLOPT_CONNECT_ONLY,1L);
    if(auto r=curl_easy_perform(curl))return closing("no connection",r)>=0;
    unsigned char nonce[16];if(!randomBytes(nonce,sizeof(nonce)))return false;
    std::string key=base64(nonce,sizeof(nonce));
    std::string request="GET "+path+" HTTP/1.1\r\nHost: "+host+"\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: "+key+"\r\n\r\n";
    if(!write(request))return false;
    uint64_t start=nowMicros();size_t end;
    while((end=input.find("\r\n\r\n"))==std::string::npos){
        char buffer[4096];size_t n=0;auto r=curl_easy_recv(curl,buffer,sizeof(buffer),&n);
        if(r==CURLE_AGAIN){if(nowMicros()-start>10000000)return false;sceKernelDelayThread(10000);continue;}
        if(r!=CURLE_OK||!n||input.size()>16384)return false;input.append(buffer,n);
    }
    std::string headers=input.substr(0,end);input.erase(0,end+4);
    if(headers.find("HTTP/1.1 101")!=0)return closing("refused",atoi(headers.c_str()+std::min<size_t>(9,headers.size())))>=0;
    std::string accept=key+"258EAFA5-E914-47DA-95CA-C5AB0DC85B11";unsigned char sha[20];
    mbedtls_sha1_ret((const unsigned char*)accept.data(),accept.size(),sha);
    return headers.find(base64(sha,sizeof(sha)))!=std::string::npos;
}
bool WebSocket::sendFrame(unsigned opcode,const std::string &s){
    if(s.size()>65535)return false;
    unsigned char mask[4];if(!randomBytes(mask,4))return false;
    std::string frame;frame.reserve(8+s.size());frame+=char(0x80|opcode);
    if(s.size()<126)frame+=char(0x80|s.size());
    else{frame+=char(0xfe);frame+=char(s.size()>>8);frame+=char(s.size());}
    frame.append((char*)mask,4);for(size_t i=0;i<s.size();i++)frame+=char(s[i]^mask[i%4]);return write(frame);
}
int WebSocket::closing(const char *reason,int code){failure=std::string(reason)+" ("+std::to_string(code)+")";return -1;}
int WebSocket::receive(std::string &message){
    char buf[16384];size_t n=0;auto r=curl_easy_recv(curl,buf,sizeof(buf),&n);
    if(r!=CURLE_OK&&r!=CURLE_AGAIN){
        // A dead link says so each time; anything else has passed by the next look.
        if(++errors<10)return 0;
        long system=0;curl_easy_getinfo(curl,CURLINFO_OS_ERRNO,&system);return closing("read error",int(system?system:r));
    }
    errors=0;
    if(r==CURLE_OK&&!n)return closing("closed without a word");
    input.append(buf,n);if(input.size()>MAX_MESSAGE+16)return closing("too much data");
    while(input.size()>=2){
        auto p=(const unsigned char*)input.data();bool fin=p[0]&128;unsigned op=p[0]&15;
        if(p[0]&0x70||p[1]&128)return closing("not a frame",p[0]);
        uint64_t len=p[1]&127;size_t header=2;
        if(len==126){if(input.size()<4)return 0;len=(p[2]<<8)|p[3];header=4;}
        else if(len==127){if(input.size()<10)return 0;len=0;for(int i=2;i<10;i++)len=(len<<8)|p[i];header=10;}
        if(len>MAX_MESSAGE)return closing("message too long",int(len));if(input.size()<header+len)return 0;
        std::string payload=input.substr(header,len);input.erase(0,header+len);
        if(op>=8){if(!fin||len>125)return closing("not a frame",p[0]);if(op==8)return closing("closed by Spotify",len<2?0:(uint8_t(payload[0])<<8)|uint8_t(payload[1]));if(op==9&&!sendFrame(10,payload))return closing("no answer to a ping sent");continue;}
        if(op!=0&&op!=1)return closing("unknown frame",op);
        if((op==0&&!fragmented)||(op==1&&fragmented))return closing("fragments out of order",op);
        if(op==1)fragmented=!fin;
        fragment+=payload;if(fragment.size()>MAX_MESSAGE)return closing("message too long");
        if(fin){message=std::move(fragment);fragment.clear();fragmented=false;return 1;}
    }return 0;
}
