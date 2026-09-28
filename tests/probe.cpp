#include "Utils.h"
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <psppower.h>
#include <curl/curl.h>
#include <atomic>
#include <cstdlib>
#include <netdb.h>
#include <arpa/inet.h>
PSP_MODULE_INFO("spotiPSP",0,0,1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(32*1024);
std::atomic<int> stage{0};
void *network(void*) {
    if(!init_network()) {stage=-1;return nullptr;}
    stage=1; curl_global_init(CURL_GLOBAL_DEFAULT);
    auto host=gethostbyname("apresolve.spotify.com");
    logLine("DNS %s",host?inet_ntoa(*reinterpret_cast<in_addr*>(host->h_addr)):"failed");
    uint8_t *b=nullptr; long status=0;
    int h=download("http://apresolve.spotify.com/?type=accesspoint",&b,"GET","",{},&status);
    logLine("probe HTTP status=%ld bytes=%d",status,h);free(b);b=nullptr;
    int n=download("https://apresolve.spotify.com/?type=accesspoint",&b,"GET","",{},&status);
    logLine("probe HTTPS status=%ld bytes=%d free=%u",status,n,sceKernelTotalFreeMemSize());
    free(b); stage=status==200&&n>0?2:-2;
    return nullptr;
}
int main() {
    remove("spotipsp.log");
    scePowerSetClockFrequency(333,333,166);
    pspDebugScreenInit();
    start_pthread(network,nullptr,512*1024);
    while(true) {
        pspDebugScreenSetXY(0,0);
        pspDebugScreenPrintf("spotiPSP network probe\nNetwork / HTTPS stage: %d\nFree kernel memory: %u\n",stage.load(),sceKernelTotalFreeMemSize());
        sceDisplayWaitVblankStart(); sceKernelDelayThread(100000);
    }
}
