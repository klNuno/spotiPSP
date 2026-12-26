#include "Utils.h"
#include "Config.h"
#include <TaskPriority.h>
#include <curl/curl.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <pthread.h>
#include <pspnet.h>
#include <pspnet_inet.h>
#include <pspnet_apctl.h>
#include <pspnet_resolver.h>
#include <psputility.h>
#include <pspthreadman.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <ctime>
#include <malloc.h>
#include <atomic>
#ifdef SPOTIPSP_DEVKIT
static std::atomic<uint32_t> httpRequests{0},httpConnections{0},httpTime{0};
HttpProfile httpProfile() { return {httpRequests.load(),httpConnections.load(),httpTime.load()}; }
#endif

void spotipsp_diagnostic(const char *stage) {
    auto heap = mallinfo();
    SceKernelTimeval legacy{};
    int legacyResult = sceKernelLibcGettimeofday(&legacy, nullptr);
    logLine("stage=%s kernel_free=%u heap_used=%u heap_free=%u stack_free=%d clock=%lld legacy_clock=%u legacy_result=%d", stage,
            sceKernelTotalFreeMemSize(), unsigned(heap.uordblks), unsigned(heap.fordblks),
            sceKernelGetThreadStackFreeSize(0), static_cast<long long>(time(nullptr)),
            unsigned(legacy.tv_sec), legacyResult);
}

static thread_local int lastHttpFailure = 0;
void curl_record_result(void *handle, int result, const char *operation) {
    lastHttpFailure = result;
    if (!result) return;
    long verification = 0;
    curl_easy_getinfo(static_cast<CURL *>(handle), CURLINFO_SSL_VERIFYRESULT, &verification);
    logLine("%s transport failure code=%d tls_verify=%lx clock=%lld", operation, result,
            verification, static_cast<long long>(time(nullptr)));
}
std::string httpFailureMessage() {
    switch (lastHttpFailure) {
    case CURLE_PEER_FAILED_VERIFICATION: return "HTTPS certificate rejected. Press X to retry.";
    case CURLE_SSL_CACERT_BADFILE: return "CA file unavailable. Reinstall app assets.";
    case CURLE_COULDNT_RESOLVE_HOST: return "Spotify lookup failed. Check Wi-Fi.";
    case CURLE_OPERATION_TIMEDOUT: return "Spotify request timed out. Press X to retry.";
    default: return "Could not get an account token. Press X to retry.";
    }
}

// Every line used to open, append and close the log on the Memory Stick under
// one lock, from the network, chunk and decoder threads alike. On hardware a
// Memory Stick write can block for tens of milliseconds. Lines now go to a
// bounded buffer that a low-priority thread appends every 200 ms.
static std::mutex logBufferMutex;
static std::string logPending;
static uint32_t logDropped = 0;
static bool logWriterStarted = false;
static constexpr size_t LogBufferLimit = 64 * 1024;

void logFlush() {
    static std::mutex fileMutex;
    std::lock_guard<std::mutex> file(fileMutex);
    std::string batch;
    uint32_t dropped;
    {
        std::lock_guard<std::mutex> g(logBufferMutex);
        batch.swap(logPending);
        dropped = logDropped;
        logDropped = 0;
    }
    if (batch.empty() && !dropped) return;
    FILE *f=fopen("spotipsp.log", "a");
    if (!f) return;
    if (dropped) fprintf(f, "%llu log dropped=%u lines\n", static_cast<unsigned long long>(nowMicros()/1000), unsigned(dropped));
    fwrite(batch.data(), 1, batch.size(), f);
    fclose(f);
}

static void *logWriter(void *) {
    setTaskPriority(TaskPriority::Log);
    for (;;) {
        sceKernelDelayThread(200000);
        logFlush();
    }
    return nullptr;
}

void logLine(const char *format, ...) {
    char line[1024];
    int n = snprintf(line, sizeof(line), "%llu ", static_cast<unsigned long long>(nowMicros()/1000));
    va_list args; va_start(args,format);
    int m = vsnprintf(line + n, sizeof(line) - n - 1, format, args);
    va_end(args);
    size_t length = std::min(sizeof(line) - 2, size_t(n) + size_t(m < 0 ? 0 : m));
    line[length] = '\n';
    std::lock_guard<std::mutex> g(logBufferMutex);
    if (!logWriterStarted) logWriterStarted = start_pthread(logWriter, nullptr, 16 * 1024);
    if (logPending.size() + length + 1 > LogBufferLimit) { logDropped++; return; }
    logPending.append(line, length + 1);
}

static std::atomic<uint32_t> decodeMicros{0}, decodeBytes{0};
void spotipsp_decode_sample(uint32_t micros, uint32_t bytes) {
    decodeMicros += micros;
    decodeBytes += bytes;
}
DecodeStats takeDecodeStats() {
    return {decodeMicros.exchange(0), decodeBytes.exchange(0)};
}
bool start_pthread(void *(*fn)(void *), void *arg, size_t stack) {
    pthread_attr_t attr; pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr,stack);
    pthread_attr_setdetachstate(&attr,PTHREAD_CREATE_DETACHED);
    pthread_t t; int r=pthread_create(&t,&attr,fn,arg);
    pthread_attr_destroy(&attr); return r==0;
}
// Counts the times the Wi-Fi was joined: a connection kept from before is dead,
// and nothing says so until it times out.
static std::atomic<unsigned> networkJoined{0};
bool network_up() {int state=0;return sceNetApctlGetState(&state)>=0&&state==4;}
bool init_network() {
    static bool initialized=false;
    if(!initialized){
    sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON);
    sceUtilityLoadNetModule(PSP_NET_MODULE_INET);
    int r=sceNetInit(512*1024,42,32*1024,42,32*1024);
    logLine("net init=%08x",r);
    sceNetInetInit(); sceNetResolverInit(); sceNetApctlInit(32*1024,48);
    initialized=true;
    }
    if(network_up())return true;
    sceNetApctlDisconnect();
    int r=-1;
    uint64_t begin=nowMicros();
    while(nowMicros()-begin<30000000) {
        // Refused while the last connection is still closing.
        if(r<0){r=sceNetApctlConnect(1);logLine("network profile 1 connect=%08x",r);}
        if(network_up()) { networkJoined++;logLine("network connected"); return true; }
        sceKernelDelayThread(r<0?1000000:100000);
    }
    logLine("network connection timed out"); return false;
}
// The root certificates, read once. curl read the file and decoded every root
// again for each connection, and each connection kept its own copy.
// Threads share them without a lock: checking a signature writes one thing in a
// root, the cached R^2 mod N of its key, and mbedTLS 2.28 stores its pointer
// last, in one word. Two threads at once compute it twice, no more. An elliptic
// curve key is copied before each check.
static mbedtls_x509_crt *rootCertificates() {
    static mbedtls_x509_crt chain;static bool ready=false;static std::mutex mutex;
    std::lock_guard<std::mutex> guard(mutex);
    if(ready)return &chain;
    uint64_t begin=nowMicros();unsigned heap=mallinfo().uordblks;mbedtls_x509_crt_init(&chain);
    int r=mbedtls_x509_crt_parse_file(&chain,TLS_CA_BUNDLE);
    if(r<0||!chain.version){logLine("root certificates: %d",r);mbedtls_x509_crt_free(&chain);return nullptr;}
    int count=0;for(auto c=&chain;c;c=c->next)count++;
    logLine("%d root certificates in %u ms, %u KB",count,unsigned((nowMicros()-begin)/1000),(unsigned(mallinfo().uordblks)-heap)/1024);
    ready=true;return &chain;
}
void warm_tls(){rootCertificates();}
static CURLcode trustRoots(CURL*,void *config,void*) {
    auto chain=rootCertificates();if(!chain)return CURLE_SSL_CACERT_BADFILE;
    auto c=static_cast<mbedtls_ssl_config*>(config);mbedtls_ssl_conf_ca_chain(c,chain,nullptr);
    // The cheapest curve first: mbedTLS offers the largest ones first, which
    // cost several times more for the same connection.
    static const mbedtls_ecp_group_id curves[]={MBEDTLS_ECP_DP_SECP256R1,MBEDTLS_ECP_DP_CURVE25519,MBEDTLS_ECP_DP_SECP384R1,MBEDTLS_ECP_DP_SECP521R1,MBEDTLS_ECP_DP_NONE};
    mbedtls_ssl_conf_curves(c,curves);return CURLE_OK;
}
void curl_apply_tls(void *handle) {
    CURL *h=static_cast<CURL*>(handle);
    curl_easy_setopt(h,CURLOPT_USERAGENT,USER_AGENT);
    curl_easy_setopt(h,CURLOPT_CAINFO,nullptr);
    curl_easy_setopt(h,CURLOPT_SSL_CTX_FUNCTION,trustRoots);
    curl_easy_setopt(h,CURLOPT_CAPATH,nullptr);
    curl_easy_setopt(h,CURLOPT_SSL_VERIFYPEER,1L);
    curl_easy_setopt(h,CURLOPT_SSL_VERIFYHOST,2L);
    curl_easy_setopt(h,CURLOPT_SSLVERSION,CURL_SSLVERSION_TLSv1_2);
    curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,12L);
    curl_easy_setopt(h,CURLOPT_TIMEOUT,30L);
    curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);
}
static size_t writeBody(char *data,size_t size,size_t count,void *ctx) {
    auto &body=*static_cast<std::string*>(ctx); size_t n=size*count;
    if(n>2*1024*1024 || body.size()+n>2*1024*1024) return 0;
    body.append(data,n); return n;
}
// Each worker owns its easy handle; reset preserves TLS sessions and connections.
struct HttpSession {
    CURL *handle=nullptr;unsigned joined=0;
    CURL *get(){
        if(handle&&joined!=networkJoined){curl_easy_cleanup(handle);handle=nullptr;}
        if(!handle){joined=networkJoined;handle=curl_easy_init();}
        return handle;
    }
    ~HttpSession(){if(handle)curl_easy_cleanup(handle);}
};
int download(const char *url,uint8_t **out,const char *method,std::string body,Headers headers,long *status) {
    *out=nullptr; if(status) *status=0;
    static thread_local HttpSession session;
    CURL *h=session.get(); if(!h) return 0;
    curl_easy_reset(h);curl_easy_setopt(h,CURLOPT_MAXCONNECTS,2L);
    char error[CURL_ERROR_SIZE]={0};
    curl_easy_setopt(h,CURLOPT_ERRORBUFFER,error);
    curl_apply_tls(h); std::string reply;
    curl_easy_setopt(h,CURLOPT_URL,url);
    curl_easy_setopt(h,CURLOPT_CUSTOMREQUEST,method);
    curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,writeBody);
    curl_easy_setopt(h,CURLOPT_WRITEDATA,&reply);
    if(body.size() || strcmp(method,"GET")) {
        curl_easy_setopt(h,CURLOPT_POSTFIELDS,body.data());
        curl_easy_setopt(h,CURLOPT_POSTFIELDSIZE,static_cast<long>(body.size()));
    }
    curl_slist *hl=nullptr;
    for(auto &s:headers) hl=curl_slist_append(hl,s.c_str());
    curl_easy_setopt(h,CURLOPT_HTTPHEADER,hl);
#ifdef SPOTIPSP_DEVKIT
    uint64_t started=nowMicros();
#endif
    auto rc=curl_easy_perform(h); long code=0;
#ifdef SPOTIPSP_DEVKIT
    long connections=0;curl_easy_getinfo(h,CURLINFO_NUM_CONNECTS,&connections);
    httpRequests++;httpConnections+=connections;httpTime+=nowMicros()-started;
#endif
    curl_record_result(h,rc,"HTTP");
    curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&code);
    // Drop stack pointers before their storage is freed, retaining the connection cache.
    curl_easy_reset(h);curl_slist_free_all(hl);
    if(rc!=CURLE_OK) {logLine("HTTP failed: %s (%s)",curl_easy_strerror(rc),error); return 0;}
    if(status) *status=code;
    if(code<200||code>=300)logLine("HTTP response status=%ld bytes=%u",code,unsigned(reply.size()));
    *out=static_cast<uint8_t*>(malloc(reply.size()+1));
    if(!*out) return 0;
    memcpy(*out,reply.data(),reply.size()); (*out)[reply.size()]=0;
    return reply.size();
}
int spclient_get(const char *url,const std::string &bearer,uint8_t **out,long *status,const char *accept,const std::string *body,const char *type) {
    Headers h={"Authorization: Bearer "+bearer};
    if(accept) h.push_back(std::string("Accept: ")+accept);
    if(type) h.push_back(std::string("Content-Type: ")+type);
    return download(url,out,body?"POST":"GET",body?*body:"",h,status);
}
int image_get(const char *url,uint8_t **out) {
#ifdef SPOTIPSP_DEVKIT
    // The demo's covers, next to the program.
    if(strncmp(url,"demo:",5)==0){
        FILE *f=fopen((std::string("demo/")+(url+5)).c_str(),"rb");if(!f)return 0;
        fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
        *out=static_cast<uint8_t*>(malloc(n));n=long(fread(*out,1,n,f));fclose(f);return int(n);
    }
#endif
    return download(url,out);
}
