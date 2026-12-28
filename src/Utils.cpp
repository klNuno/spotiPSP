#include "Utils.h"
#include "Dns.h"
#include "RetryAfter.h"
#include "Sockets.h"
#include "WifiJoin.h"
#include "Config.h"
#include <Floats.h>
#include <TaskPriority.h>
#include <curl/curl.h>
#include <mbedtls/base64.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <pthread.h>
#include <pspnet.h>
#include <pspnet_inet.h>
#include <pspnet_apctl.h>
#include <pspnet_resolver.h>
#include <psputility.h>
#include <psputility_netparam.h>
#include <psputility_sysparam.h>
#include <pspwlan.h>
#include <pspthreadman.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <condition_variable>
#include <mutex>
#include <ctime>
#include <malloc.h>
#include <atomic>
#include <vector>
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
// Since the handshake began: a resumed one checks no certificate.
static thread_local uint32_t certificateFaults = 0;
static thread_local bool certificatesChecked = false;
static std::atomic<bool> datesRefused{false};
bool clockWrong() { return datesRefused || time(nullptr) < 1767225600; }  // 2026
static int certificateChecked(void *, mbedtls_x509_crt *, int depth, uint32_t *faults) {
    certificatesChecked = true;
    certificateFaults |= *faults;
    constexpr uint32_t Dates = MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE;
    // The server's own comes last. A date and nothing else: the clock, not a stranger.
    if (!depth) datesRefused = certificateFaults && !(certificateFaults & ~Dates);
    return 0;
}
void curl_record_result(void *handle, int result, const char *operation) {
    lastHttpFailure = result;
#ifdef SPOTIPSP_DEVKIT
    double connected = 0, secured = 0; long fresh = 0;
    curl_easy_getinfo(static_cast<CURL *>(handle), CURLINFO_NUM_CONNECTS, &fresh);
    curl_easy_getinfo(static_cast<CURL *>(handle), CURLINFO_CONNECT_TIME, &connected);
    curl_easy_getinfo(static_cast<CURL *>(handle), CURLINFO_APPCONNECT_TIME, &secured);
    if (fresh && secured > 0) logLine("handshake resumed=%d ms=%u", !certificatesChecked, unsigned((secured - connected) * 1000));
#endif
    if (!result) { datesRefused = false; return; }
    long verification = 0;
    curl_easy_getinfo(static_cast<CURL *>(handle), CURLINFO_SSL_VERIFYRESULT, &verification);
    logLine("%s transport failure code=%d tls_verify=%lx clock=%lld%s", operation, result,
            verification, static_cast<long long>(time(nullptr)), clockWrong() ? " wrong" : "");
}
std::string httpFailureMessage() {
    switch (lastHttpFailure) {
    case CURLE_PEER_FAILED_VERIFICATION: return "The server's certificate was refused.";
    case CURLE_SSL_CACERT_BADFILE: return "The assets folder is not complete. Install spotiPSP again.";
    case CURLE_COULDNT_CONNECT: return "The server does not answer. Check the Wi-Fi.";
    case CURLE_COULDNT_RESOLVE_HOST: return "The server was not found. Check the Wi-Fi.";
    case CURLE_OPERATION_TIMEDOUT: return "The server took too long to answer.";
    default: return "Your account could not be opened.";
    }
}

// Every line used to open, append and close the log on the Memory Stick under
// one lock, from the network, chunk and decoder threads alike. On hardware a
// Memory Stick write can block for tens of milliseconds. Lines now go to a
// bounded buffer that a low-priority thread wakes to coalesce over 200 ms and
// then sleeps until the next line arrives.
static std::mutex logBufferMutex;
static std::condition_variable logBufferCv;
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
        {
            std::unique_lock<std::mutex> g(logBufferMutex);
            logBufferCv.wait(g, [] { return !logPending.empty() || logDropped != 0; });
        }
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
    bool wake = false;
    {
        std::lock_guard<std::mutex> g(logBufferMutex);
        if (!logWriterStarted) logWriterStarted = start_pthread(logWriter, nullptr, 16 * 1024);
        wake = logPending.empty() && logDropped == 0;
        if (logPending.size() + length + 1 > LogBufferLimit) { logDropped++; }
        else { logPending.append(line, length + 1); }
    }
    if (wake) logBufferCv.notify_one();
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
    struct Start { void *(*fn)(void *); void *arg; };
    auto first=new Start{fn,arg};
    pthread_attr_t attr; pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr,stack);
    pthread_attr_setdetachstate(&attr,PTHREAD_CREATE_DETACHED);
    pthread_t t; int r=pthread_create(&t,&attr,[](void *p)->void*{
        Start s=*static_cast<Start*>(p);delete static_cast<Start*>(p);
        bell::calmFloats();return s.fn(s.arg);
    },first);
    pthread_attr_destroy(&attr); if(r)delete first; return r==0;
}
// Counts the times the Wi-Fi was joined: a connection kept from before is dead,
// and nothing says so until it times out.
static std::atomic<unsigned> networkJoined{0};
bool network_up() {int state=0;return sceNetApctlGetState(&state)>=0&&state==4;}
// What the firmware says of the Wi-Fi. It calls from a thread of its own, which
// must not take our locks: the lines are written later, by logWifi.
struct WifiEvent{uint64_t at;int from,to,event,error;};
static WifiEvent wifiEvents[32];
static std::atomic<unsigned> wifiEventCount{0},wifiErrors{0};
static void onWifi(int from,int to,int event,int error,void*){
    unsigned n=wifiEventCount;wifiEvents[n%32]={nowMicros(),from,to,event,error};wifiEventCount=n+1;
    if(event==PSP_NET_APCTL_EVENT_ERROR)wifiErrors++;
}
template<class T> static T wifiInfo(int code,T SceNetApctlInfo::*field,T other){
    SceNetApctlInfo info{};return sceNetApctlGetInfo(code,&info)<0?other:info.*field;
}
// The interface and the thread that joins the Wi-Fi both report.
static std::mutex wifiMutex;
void logWifi(){
    std::lock_guard<std::mutex> guard(wifiMutex);static unsigned written=0;
    for(unsigned n=wifiEventCount;written!=n;written++){
        if(n-written>32)written=n-32;
        auto e=wifiEvents[written%32];
        logLine("wifi %llu state %d>%d event=%d error=%08x",static_cast<unsigned long long>(e.at/1000),e.from,e.to,e.event,unsigned(e.error));
    }
}
std::string wifiReport(){
    std::lock_guard<std::mutex> guard(wifiMutex);
    SceNetMallocStat memory{};sceNetGetMallocStat(&memory);
    SceKernelSystemStatus system{};system.size=sizeof(system);sceKernelReferSystemStatus(&system);
    static uint64_t idleBefore=0,before=0;
    uint64_t idle=(uint64_t(system.idleClocks.hi)<<32)|system.idleClocks.low,now=nowMicros(),span=now-before;
    unsigned busy=before&&span?100-unsigned(std::min<uint64_t>(100,(idle-idleBefore)*100/span)):0;
    idleBefore=idle;before=now;
    char text[180];
    snprintf(text,sizeof(text),"wifi=%d signal=%u channel=%u lost_starts=%u net_free=%u net_least=%u kernel_free=%u cpu=%u top_socket=%d",network_up(),
        unsigned(wifiInfo(PSP_NET_APCTL_INFO_STRENGTH,&SceNetApctlInfo::strength,(unsigned char)0)),
        unsigned(wifiInfo(PSP_NET_APCTL_INFO_CHANNEL,&SceNetApctlInfo::channel,(unsigned char)0)),
        takeRetries(),unsigned(memory.free),unsigned(memory.pool-memory.maximum),unsigned(sceKernelTotalFreeMemSize()),busy,highestSocket());
    return text;
}
std::string threadReport(){
    struct Ran{SceUID id;uint64_t micros;};
    static std::vector<Ran> last;static uint64_t before=0;
    SceUID ids[64];int count=0;std::vector<Ran> current;std::string text;
    if(sceKernelGetThreadmanIdList(SCE_KERNEL_TMID_Thread,ids,64,&count)<0)return text;
    uint64_t now=nowMicros(),span=now-before;
    for(int i=0;i<std::min(count,64);i++){
        SceKernelThreadRunStatus status{};status.size=sizeof(status);
        if(sceKernelReferThreadRunStatus(ids[i],&status)<0)continue;
        Ran ran{ids[i],(uint64_t(status.runClocks.hi)<<32)|status.runClocks.low};current.push_back(ran);
        for(const Ran &old:last)if(old.id==ran.id){
            // TaskPriority.h says who a priority is.
            unsigned share=unsigned((ran.micros-old.micros)*100/span);char one[16];
            if(share){snprintf(one,sizeof(one)," %x=%u",unsigned(status.currentPriority),share);text+=one;}
        }
    }
    last.swap(current);before=now;return text;
}
bool wifiSaving(){
    int saving=0;return sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_WLAN_POWERSAVE,&saving)>=0&&saving==PSP_SYSTEMPARAM_WLAN_POWERSAVE_ON;
}
static void logJoined(uint64_t began){
    SceNetApctlInfo access{},first{},second{},router{};
    sceNetApctlGetInfo(PSP_NET_APCTL_INFO_BSSID,&access);sceNetApctlGetInfo(PSP_NET_APCTL_INFO_GATEWAY,&router);
    sceNetApctlGetInfo(PSP_NET_APCTL_INFO_PRIMDNS,&first);sceNetApctlGetInfo(PSP_NET_APCTL_INFO_SECDNS,&second);
    // The end of its address tells one access point of the house from another.
    logLine("network connected in %u ms, access point %02x:%02x, router %s, names %s %s, power save %d, %s",unsigned((nowMicros()-began)/1000),
        access.bssid[4],access.bssid[5],router.gateway,first.primaryDns,second.secondaryDns,wifiSaving(),wifiReport().c_str());
}
std::string wifiName(){
    SceNetApctlInfo name{};if(!network_up()||sceNetApctlGetInfo(PSP_NET_APCTL_INFO_SSID,&name)<0)return "";
    auto text=reinterpret_cast<const char*>(name.ssid);return std::string(text,strnlen(text,sizeof(name.ssid)));
}
static std::atomic<WifiProblem> wifiFault{WifiProblem::None};
WifiProblem wifiProblem(){return wifiFault;}
// The saved connections of the console, the last one that worked first. Its
// number is the only byte of this file.
static const char *const LastWifi="wifi.last";
static int savedWifi(int (&ids)[10],int &last){
    int count=0;last=0;if(FILE *f=fopen(LastWifi,"rb")){last=fgetc(f);fclose(f);}
    for(int id=1;id<=10;id++)if(!sceUtilityCheckNetParam(id)){
        ids[count++]=id;if(id==last)std::rotate(ids,ids+count-1,ids+count);
    }
    return count;
}
// Held while the Wi-Fi is being joined, by us or in the console's own window.
static std::mutex joining;
static std::atomic<bool> choosing{false};
bool chooseWifi(const std::function<bool()> &window){
    // Whoever joins gives up: this is asked for when nothing can be joined.
    choosing=true;std::unique_lock<std::mutex> alone(joining,std::defer_lock);
    for(int i=0;i<60&&!alone.try_lock();i++)sceKernelDelayThread(50000);
    choosing=false;if(!alone)return false;
    // Also an attempt that just gave up: the window wants the Wi-Fi at rest.
    int state;sceNetApctlDisconnect();
    for(int i=0;i<20&&sceNetApctlGetState(&state)>=0&&state!=PSP_NET_APCTL_STATE_DISCONNECTED;i++)sceKernelDelayThread(100000);
    bool shown=window();logWifi();
    if(!network_up())return shown;
    wifiFault=WifiProblem::None;networkJoined++;logJoined(nowMicros());
    // The next start joins this one first.
    SceNetApctlInfo mine{};netData saved{};
    if(sceNetApctlGetInfo(PSP_NET_APCTL_INFO_PROFILE_NAME,&mine)>=0)for(int id=1;id<=10;id++)
        if(!sceUtilityCheckNetParam(id)&&sceUtilityGetNetParam(id,PSP_NETPARAM_NAME,&saved)>=0&&!strncmp(saved.asString,mine.name,sizeof(mine.name))){
            if(FILE *f=fopen(LastWifi,"wb")){fputc(id,f);fclose(f);}
            break;
        }
    return true;
}
bool init_network(bool again) {
    static bool initialized=false;
    if(!initialized){
    sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON);
    sceUtilityLoadNetModule(PSP_NET_MODULE_INET);
    // These threads carry every packet. At their usual 42 and 48 they came after
    // the decoder, the handshakes and whoever waited for them.
    int r=-1,priority=0;
    for(int p:{int(TaskPriority::Stack),42})if((r=sceNetInit(512*1024,p,32*1024,p,32*1024))>=0){priority=p;break;}
    logLine("net init=%08x priority=%d",r,priority);if(!priority)priority=42;
    sceNetInetInit(); sceNetResolverInit(); r=sceNetApctlInit(32*1024,priority);if(r<0)logLine("apctl init=%08x",r);sceNetApctlAddHandler(onWifi,nullptr);
    initialized=true;
    }
    // Whoever waited here while the console's window joined one keeps it.
    unsigned joins=networkJoined;std::lock_guard<std::mutex> alone(joining);
    if(network_up()&&(!again||networkJoined!=joins)){wifiFault=WifiProblem::None;return true;}
    sceNetApctlDisconnect();
    for(int i=0;i<20&&network_up();i++)sceKernelDelayThread(100000);
    struct Firmware {
        int ids[10],count,last,used;
        uint64_t now(){return nowMicros();}
        bool up(){return network_up();}
        bool off(){return choosing||!sceWlanGetSwitchState();}
        int state(){int s=0;sceNetApctlGetState(&s);return s;}
        unsigned errors(){return wifiErrors;}
        void leave(){logWifi();logLine("wifi attempt ends in state %d",state());sceNetApctlDisconnect();}
        // The first one twice: a failure is often a matter of a moment.
        int join(unsigned n){used=ids[n?(n-1)%count:0];int r=sceNetApctlConnect(used);logLine("network profile %d of %d connect=%08x",used,count,r);return r;}
        void wait(unsigned us){sceKernelDelayThread(us);}
    } firmware;
    firmware.count=savedWifi(firmware.ids,firmware.last);uint64_t begin=nowMicros();
    bool joined=firmware.count&&joinWifi(firmware,firmware.count>1?45000000:30000000);
    logWifi();
    if(!joined){
        wifiFault=!sceWlanGetSwitchState()?WifiProblem::SwitchOff:firmware.count?WifiProblem::NotJoined:WifiProblem::NoProfile;
        logLine("no network after %u ms, problem %d",unsigned((nowMicros()-begin)/1000),int(wifiFault.load()));return false;
    }
    wifiFault=WifiProblem::None;networkJoined++;
    if(firmware.used!=firmware.last)if(FILE *f=fopen(LastWifi,"wb")){fputc(firmware.used,f);fclose(f);}
    // Its address comes first, the name servers a moment later: a name asked for
    // in between can wait for many seconds.
    in_addr servers[2];uint64_t at=nowMicros();int known;
    while(!(known=nameServers(servers))&&nowMicros()-at<2000000)sceKernelDelayThread(50000);
    logLine("%d name servers after %u ms",known,unsigned((nowMicros()-at)/1000));
    logJoined(begin);return true;
}
// The root certificates, read once. curl read the file and decoded every root
// again for each connection, and each connection kept its own copy.
// Threads share them without a lock: checking a signature writes one thing in a
// root, the cached R^2 mod N of its key, and mbedTLS 2.28 stores its pointer
// last, in one word. Two threads at once compute it twice, no more. An elliptic
// curve key is copied before each check.
static mbedtls_x509_crt *rootCertificates() {
    static mbedtls_x509_crt chain;
    static std::vector<uint8_t> derStore;
    static bool ready=false;
    static std::mutex mutex;
    std::lock_guard<std::mutex> guard(mutex);
    if(ready)return &chain;
    uint64_t begin=nowMicros();unsigned heap=mallinfo().uordblks;mbedtls_x509_crt_init(&chain);
    int r=-1;
    if(FILE *f=fopen(TLS_CA_BUNDLE,"rb")){
        fseek(f,0,SEEK_END);long sz=ftell(f);rewind(f);
        std::string pem;
        if(sz>0){pem.resize(size_t(sz));if(fread(&pem[0],1,size_t(sz),f)!=size_t(sz))pem.clear();}
        fclose(f);
        static const char kBeg[]="-----BEGIN CERTIFICATE-----";
        static const char kEnd[]="-----END CERTIFICATE-----";
        std::vector<std::pair<size_t,size_t>> slices;
        derStore.resize(pem.size()*3/4+64);
        size_t outPos=0,pos=0;
        while((pos=pem.find(kBeg,pos))!=std::string::npos){
            pos+=sizeof(kBeg)-1;
            while(pos<pem.size()&&(pem[pos]=='\r'||pem[pos]=='\n'))pos++;
            size_t end=pem.find(kEnd,pos);
            if(end==std::string::npos)break;
            size_t olen=0;
            if(mbedtls_base64_decode(derStore.data()+outPos,derStore.size()-outPos,&olen,
                                     reinterpret_cast<const unsigned char*>(pem.data()+pos),end-pos)==0&&olen>0){
                slices.push_back({outPos,olen});
                outPos+=olen;
            }
            pos=end+sizeof(kEnd)-1;
        }
        pem.clear();pem.shrink_to_fit();
        if(!slices.empty()){
            derStore.resize(outPos);
            derStore.shrink_to_fit();
            mbedtls_x509_crt *tail=&chain;
            int parsed=0;
            for(const auto &sl:slices){
                if(mbedtls_x509_crt_parse_der_nocopy(tail,derStore.data()+sl.first,sl.second)==0){
                    parsed++;
                    while(tail->next)tail=tail->next;
                }
            }
            r=parsed>0?0:-1;
        }else{
            derStore.clear();derStore.shrink_to_fit();
            r=mbedtls_x509_crt_parse_file(&chain,TLS_CA_BUNDLE);
        }
    }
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
    mbedtls_ssl_conf_curves(c,curves);
    // curl turns them off, and many servers resume a connection with them only.
    mbedtls_ssl_conf_session_tickets(c,MBEDTLS_SSL_SESSION_TICKETS_ENABLED);
    certificatesChecked=false;certificateFaults=0;mbedtls_ssl_conf_verify(c,certificateChecked,nullptr);
    return CURLE_OK;
}
// The TLS sessions of every thread, eight at most, for as long as the program
// runs: a host seen before needs no certificates and no new keys, even after the
// Wi-Fi was joined again. Connections stay with their thread.
static CURLSH *tlsSessions(){
    static std::mutex locks[CURL_LOCK_DATA_LAST];
    static CURLSH *share=[]{
        CURLSH *s=curl_share_init();if(!s)return s;
        curl_share_setopt(s,CURLSHOPT_LOCKFUNC,+[](CURL*,curl_lock_data what,curl_lock_access,void*){locks[what].lock();});
        curl_share_setopt(s,CURLSHOPT_UNLOCKFUNC,+[](CURL*,curl_lock_data what,void*){locks[what].unlock();});
        curl_share_setopt(s,CURLSHOPT_SHARE,CURL_LOCK_DATA_SSL_SESSION);return s;
    }();
    return share;
}
static curl_socket_t openForCurl(void*,curlsocktype,curl_sockaddr *to){
    int s=to->family==AF_INET?openSocket(*reinterpret_cast<sockaddr_in*>(&to->addr)):-1;
    return s<0?CURL_SOCKET_BAD:s;
}
static int alreadyConnected(void*,curl_socket_t,curlsocktype){return CURL_SOCKOPT_ALREADY_CONNECTED;}
void curl_apply_tls(void *handle) {
    CURL *h=static_cast<CURL*>(handle);
    curl_easy_setopt(h,CURLOPT_USERAGENT,USER_AGENT);
    curl_easy_setopt(h,CURLOPT_CAINFO,nullptr);
    curl_easy_setopt(h,CURLOPT_SSL_CTX_FUNCTION,trustRoots);
    curl_easy_setopt(h,CURLOPT_CAPATH,nullptr);
    curl_easy_setopt(h,CURLOPT_SSL_VERIFYPEER,1L);
    curl_easy_setopt(h,CURLOPT_SSL_VERIFYHOST,2L);
    curl_easy_setopt(h,CURLOPT_SSLVERSION,CURL_SSLVERSION_TLSv1_2);
    // The socket comes connected: twelve seconds at most for that, then the handshake.
    curl_easy_setopt(h,CURLOPT_OPENSOCKETFUNCTION,openForCurl);
    curl_easy_setopt(h,CURLOPT_SOCKOPTFUNCTION,alreadyConnected);
    curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,20L);
    curl_easy_setopt(h,CURLOPT_TIMEOUT,30L);
    curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(h,CURLOPT_SHARE,tlsSessions());
}
static size_t writeBody(char *data,size_t size,size_t count,void *ctx) {
    auto &body=*static_cast<std::string*>(ctx); size_t n=size*count;
    if(n>2*1024*1024 || body.size()+n>2*1024*1024) return 0;
    // curl is C: what is thrown here would end the program, not the request.
    try { body.append(data,n); } catch(const std::exception &) { logLine("no memory for an answer of %u bytes",unsigned(body.size()+n)); return 0; }
    return n;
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
static thread_local HttpSession session;
static thread_local int retrySeconds=0;
int retryAfter(){return retrySeconds;}
static size_t readHeader(char *line,size_t size,size_t count,void*){
    int seconds=retryAfterOf(line,size*count);if(seconds>=0)retrySeconds=seconds;
    return size*count;
}
#ifdef SPOTIPSP_DEVKIT
std::string flagLine(const char *name){
    char line[80]={0};if(FILE *f=fopen(name,"rb")){fgets(line,sizeof(line),f);fclose(f);}
    return std::string(line,strcspn(line,"\r\n"));
}
std::string served(const char *url){
    static const std::string server=flagLine("server.flag");
    return server.empty()||strncmp(url,"https://",8)?url:server+(url+7);
}
#endif
int download(const char *url,uint8_t **out,const char *method,std::string body,Headers headers,long *status) {
    *out=nullptr; if(status) *status=0;
#ifdef SPOTIPSP_DEVKIT
    auto real=served(url);url=real.c_str();
#endif
    retrySeconds=0;
    CURL *h=session.get(); if(!h) return 0;
    curl_easy_reset(h);curl_easy_setopt(h,CURLOPT_MAXCONNECTS,2L);
    char error[CURL_ERROR_SIZE]={0};
    curl_easy_setopt(h,CURLOPT_ERRORBUFFER,error);
    curl_apply_tls(h); std::string reply;
    curl_easy_setopt(h,CURLOPT_URL,url);
    curl_easy_setopt(h,CURLOPT_CUSTOMREQUEST,method);
    curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,writeBody);
    curl_easy_setopt(h,CURLOPT_WRITEDATA,&reply);
    curl_easy_setopt(h,CURLOPT_HEADERFUNCTION,readHeader);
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
    if(code!=429&&code!=503)retrySeconds=0;
    // Drop stack pointers before their storage is freed, retaining the connection cache.
    curl_easy_reset(h);curl_slist_free_all(hl);
    if(rc!=CURLE_OK) {logLine("HTTP failed: %s (%s)",curl_easy_strerror(rc),error); return 0;}
    if(status) *status=code;
    if(code<200||code>=300)logLine("HTTP response status=%ld bytes=%u retry_after=%d",code,unsigned(reply.size()),retrySeconds);
    *out=static_cast<uint8_t*>(malloc(reply.size()+1));
    if(!*out) return 0;
    memcpy(*out,reply.data(),reply.size()); (*out)[reply.size()]=0;
    return reply.size();
}
std::string redirect_of(const char *url) {
    CURL *h=session.get();if(!h)return "";
    curl_easy_reset(h);curl_easy_setopt(h,CURLOPT_MAXCONNECTS,2L);curl_apply_tls(h);
    curl_easy_setopt(h,CURLOPT_URL,url);curl_easy_setopt(h,CURLOPT_NOBODY,1L);
    curl_easy_setopt(h,CURLOPT_TIMEOUT,10L);        // the lists wait behind it
    auto rc=curl_easy_perform(h);curl_record_result(h,rc,"HEAD");
    char *to=nullptr;if(rc==CURLE_OK)curl_easy_getinfo(h,CURLINFO_REDIRECT_URL,&to);
    std::string found=to?to:"";curl_easy_reset(h);return found;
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
