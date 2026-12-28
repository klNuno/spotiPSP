#ifdef SPOTIPSP_DEVKIT
#include "Devkit.h"
#include "Art.h"
#include "Browser.h"
#include "Draw.h"
#include "HardwareTest.h"
#include "Runtime.h"
#include "Ui.h"
#include "Utils.h"
#include "Config.h"
#include "WebSocket.h"
#include <PlainConnection.h>
#include <Logger.h>
#include <SpircController.h>
#include <TaskPriority.h>
#include <cJSON.h>
#include <malloc.h>
#include <pspnet_apctl.h>
#include <pspnet_inet.h>
#include <pspkernel.h>
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
void spotipsp_test_fail_keys(int count);
void spotipsp_test_drop_chunk(int nth);
namespace {
int ack=0;unsigned buttons=0;uint64_t polled=0,written=0;
std::string js(cJSON *obj,const char *key){auto v=cJSON_GetObjectItem(obj,key);return cJSON_IsString(v)?v->valuestring:"";}
int number(cJSON *obj,const char *key){auto v=cJSON_GetObjectItem(obj,key);return cJSON_IsNumber(v)?v->valueint:0;}
cJSON *readJson(const char *path){
    FILE *f=fopen(path,"rb");if(!f)return nullptr;
    std::string text;char b[4096];size_t n;while((n=fread(b,1,sizeof(b),f))>0)text.append(b,n);
    fclose(f);return cJSON_Parse(text.c_str());
}
void command(Runtime &runtime,Browser &browser,Ui &ui){
    auto obj=readJson("command.json");if(!obj)return;
    remove("command.json");ack=number(obj,"id");
    auto action=js(obj,"action"),value=js(obj,"value");int index=number(obj,"index");
    if(action=="search")browser.search(value,index);
    else if(action=="button")buttons=unsigned(index);
    else if(action=="bench")HardwareTest::run(false);
    else if(action=="keyfail")spotipsp_test_fail_keys(index);
    else if(action=="chunkdrop")spotipsp_test_drop_chunk(index);
    else if(action=="library")ui.show(Ui::Library);
    else if(action=="open"){browser.selected=index;browser.activate();}
    else if(action=="row"){browser.selected=std::max(0,std::min(index,int(browser.rows.size())-1));browser.metadata(browser.selected);}
    else if(action=="play")browser.play(index);
    else if(action=="uri")runtime.play({value},"",false,false);
    else if(action=="localpause")runtime.command([](SpircController &p){p.setPause(true);});
    else if(action=="quality")runtime.quality(index);
    else if(action=="shot")logLine("capture=%d",Draw::capture("screen.ppm"));
    else if(action=="here"&&!runtime.browsingOnly)runtime.net.post([&runtime]{runtime.connect.transfer(DEVICE_ID);},true);
    else if(action=="transfer"&&!runtime.browsingOnly)runtime.net.post([&runtime,value]{runtime.connect.transfer(value);},true);
    else if(action=="fake"){
        ConnectState s;s.valid=true;s.activeId="test-device";s.deviceName="Test phone";s.title="Remote playback";s.artist="Connect test";
        s.playing=true;s.durationMs=180000;s.receivedAtUs=nowMicros();runtime.connect.inject(s);
    }
    else if(action=="fakeoff")runtime.connect.release();
    else if(action=="trouble")runtime.trouble=index;
    else if(action=="song")runtime.model.setTrack("Song of "+value,"","",value,200000,"spotify:track:"+value);   // value: its cover
    else runtime.transport(action,index);
    cJSON_Delete(obj);
}
void state(Runtime &runtime,Browser &browser,Ui &ui,Art &art){
    cJSON *root=cJSON_CreateObject();auto s=runtime.model.snapshot();
    auto num=[&](const char *k,double v){cJSON_AddNumberToObject(root,k,v);};
    auto yes=[&](const char *k,bool v){cJSON_AddBoolToObject(root,k,v);};
    auto str=[&](const char *k,const std::string &v){cJSON_AddStringToObject(root,k,v.c_str());};
    num("ack",ack);num("status",runtime.status);yes("token",runtime.api.has_token());
    auto login=runtime.loginSnapshot();yes("saved_account",login.saved);
    str("pairing_address",login.address);yes("pairing_discovery",login.discoverable);
    yes("credentials_saved",runtime.credentialsSaved);yes("browsing_only",runtime.browsingOnly);
    auto draw=Draw::profile();auto http=httpProfile();
    num("draw_calls",draw.batches);num("draw_sprites",draw.sprites);num("draw_cpu_us",draw.cpuUs);num("draw_ge_us",draw.geUs);
    num("frames_built",draw.built);num("frames_drawn",draw.drawn);
    num("http_requests",http.requests);num("http_connections",http.connections);num("http_total_us",http.totalUs);
    num("free",sceKernelTotalFreeMemSize());num("bitrate",runtime.bitrate);
    auto memory=mallinfo();num("heap_used",memory.uordblks);num("heap_free",memory.fordblks);
    str("title",s.name);str("uri",s.uri);num("position_ms",s.positionMs);yes("paused",s.paused);yes("loading",s.loading);str("playback_error",s.error);
    str("page",browser.title);yes("busy",browser.busy||browser.metadataBusy||browser.sorting);str("error",browser.error);
    yes("list_busy",browser.busy);yes("metadata_busy",browser.metadataBusy);
    yes("is_library",browser.isLibrary);num("library_sort",int(browser.librarySort));
    num("track_sort",int(browser.trackSort));yes("sorting",browser.sorting);num("sort_ready",browser.sortReady);
    num("section",ui.section());num("tile",ui.tileIndex());yes("menu_open",ui.menuOpen());yes("button",ui.onButton());yes("player_open",ui.playerOpen());yes("shuffle",browser.shuffled);num("repeat",browser.repeat);num("queue_size",browser.playingQueue.size());
    num("browse_cache_bytes",browser.cache.bytes());num("selected",browser.selected);num("rows",browser.rows.size());
    if(browser.selected>=0&&browser.selected<int(browser.rows.size())){str("selected_uri",browser.rows[browser.selected].uri);num("selected_source",browser.rows[browser.selected].sourceIndex);}
    auto list=cJSON_AddArrayToObject(root,"items");
    for(int i=0;i<std::min(50,int(browser.rows.size()));i++){
        auto row=cJSON_CreateObject();auto &r=browser.rows[i];
        cJSON_AddStringToObject(row,"name",r.name.c_str());cJSON_AddStringToObject(row,"artist",r.subtitle.c_str());cJSON_AddStringToObject(row,"uri",r.uri.c_str());
        cJSON_AddNumberToObject(row,"source_index",r.sourceIndex);cJSON_AddBoolToObject(row,"unavailable",r.metadataUnavailable);cJSON_AddItemToArray(list,row);
    }
    if(auto a=runtime.audio){
        num("pcm_bytes",a->bytes);num("blocks",a->blocks);num("underruns",a->underruns);num("nonzero_blocks",a->nonzeroBlocks);
        num("buffered_bytes",a->buffered());num("rebufferings",a->rebufferings);yes("buffering",a->buffering);
    }
    yes("cover",art.shown().picture);yes("page_cover",art.page().picture);cJSON_AddItemToObject(root,"connect",cJSON_Parse(runtime.connect.debugJson().c_str()));
    char *text=cJSON_PrintUnformatted(root);
    if(FILE *f=fopen("state.tmp","wb")){fwrite(text,1,strlen(text),f);fclose(f);remove("state.json");rename("state.tmp","state.json");}
    free(text);cJSON_Delete(root);
}
CatalogItem itemOf(cJSON *j,const std::string &uri){
    CatalogItem r;auto kind=js(j,"kind");
    r.kind=kind=="artist"?CatalogItem::ARTIST:kind=="album"?CatalogItem::ALBUM:kind=="playlist"?CatalogItem::PLAYLIST:CatalogItem::TRACK;
    r.uri=uri;r.name=js(j,"name");r.subtitle=js(j,"sub");r.imageUrl=js(j,"cover");r.durationMs=number(j,"ms");r.metadataReady=true;return r;
}
}
unsigned Devkit::takeButtons(){return std::exchange(buttons,0);}
// fetch.flag: one address per line, the outcome of each in the log. "wifi-off"
// loses the Wi-Fi as a sleep does, then joins it again. "waits <n> <address>":
// what n requests nobody answers leave of the processor to a thread that comes
// after them, as a share of what it has alone.
static std::atomic<bool> counting{false};
static std::atomic<uint32_t> counted{0};
static uint32_t spare(){
    counted=0;counting=true;
    start_pthread([](void*)->void*{sceKernelChangeThreadPriority(0,42);uint32_t n=0;while(counting)n++;counted=n;return nullptr;},nullptr,16*1024);
    sceKernelDelayThread(2000000);counting=false;sceKernelDelayThread(200000);return counted;
}
static void waits(const char *line){
    static char url[256];int n=0;if(sscanf(line,"waits %d %255s",&n,url)!=2)return;
    uint32_t alone=spare();
    for(int i=0;i<n;i++)start_pthread([](void*)->void*{setTaskPriority(TaskPriority::Network);uint8_t *b=nullptr;download(url,&b);free(b);return nullptr;},nullptr,512*1024);
    sceKernelDelayThread(1000000);
    logLine("waits %d leave=%u%%",n,unsigned(uint64_t(spare())*100/std::max(1u,unsigned(alone))));
}
// "link <address:port>": the kind of socket cspot reads, which must wait for an
// answer. "socket <address:port>": a websocket, for as long as it lives, 8 s at most.
static void readLink(const char *address){
    bell::setDefaultLogger();uint64_t t=nowMicros();unsigned size=0;
    try{PlainConnection c;c.connectToAp(address);size=c.recvPacket().size();}catch(const std::exception &e){logLine("link: %s",e.what());}
    logLine("link bytes=%u ms=%u",size,unsigned((nowMicros()-t)/1000));
}
// What the threads of the sound do all the time: fail a call and leave their own
// errno behind, between a socket's answer and the look its owner has at it.
static void *noise(void*){
    setTaskPriority(TaskPriority::Receive);
    for(;;){errno=ECONNRESET;sceKernelDelayThread(200);}
}
static void socketLife(const char *address){
    WebSocket s;bool open=s.connect(address,"/");uint64_t t=nowMicros();int messages=0,r=0;std::string m;
    while(open&&nowMicros()-t<8000000&&(r=s.receive(m))>=0){messages+=r;sceKernelDelayThread(50000);}
    logLine("socket open=%d messages=%d seconds=%u end=%s",open,messages,unsigned((nowMicros()-t)/1000000),r<0||!open?s.failure.c_str():"mine");
}
void Devkit::fetch(){
    FILE *f=fopen("fetch.flag","rb");if(!f)return;
    char line[256];init_network();
    while(fgets(line,sizeof(line),f)){
        line[strcspn(line,"\r\n")]=0;
        if(!strcmp(line,"wifi-off")){
            sceNetApctlDisconnect();
            for(int i=0;i<50&&network_up();i++)sceKernelDelayThread(100000);
            bool lost=!network_up();
            logLine("wifi-off lost=%d joined=%d",lost,init_network());continue;
        }
        if(!strncmp(line,"waits",5)){waits(line);continue;}
        // Every socket after these has a number the SDK's select() can not hold.
        if(!strncmp(line,"ids ",4)){int id=0;for(int i=atoi(line+4);i>0;i--)id=sceNetInetSocket(AF_INET,SOCK_DGRAM,0);logLine("ids up to %d",id);continue;}
        if(!strncmp(line,"redirect ",9)){logLine("redirect to '%s'",redirect_of(line+9).c_str());continue;}
        if(!strcmp(line,"noise")){start_pthread(noise,nullptr,16*1024);continue;}
        if(!strcmp(line,"errno")){
            errno=EDOM;sceKernelDelayThread(50000);logLine("errno mine=%d",errno==EDOM);continue;
        }
        if(!strncmp(line,"link ",5)){readLink(line+5);continue;}
        if(!strncmp(line,"socket ",7)){socketLife(line+7);continue;}
        uint8_t *body=nullptr;long status=0;uint64_t t=nowMicros();
        int n=download(line,&body,"GET","",{},&status);free(body);
        logLine("fetch %s status=%ld bytes=%d ms=%u retry_after=%d clock_wrong=%d",line,status,n,unsigned((nowMicros()-t)/1000),retryAfter(),clockWrong());
    }
    fclose(f);auto m=mallinfo();logLine("fetch done heap_used=%u",unsigned(m.uordblks));logFlush();
}
// demo/demo.json: songs, playlists (indices of songs), and the state to show.
bool Devkit::demo(Runtime &runtime,Browser &browser,Ui &ui){
    FILE *flag=fopen("ui-demo.flag","rb");if(!flag)return false;
    char scene[32]={0};fread(scene,1,sizeof(scene)-1,flag);fclose(flag);
    std::string what=scene;runtime.status=3;runtime.credentialsSaved=true;
    if(what.compare(0,6,"status")==0){runtime.showPairing();runtime.status=atoi(scene+6);return true;}
    auto root=readJson("demo/demo.json");if(!root)return false;
    std::vector<CatalogItem> songs;std::vector<std::string> all;cJSON *j;uint64_t now=nowMicros();
    cJSON_ArrayForEach(j,cJSON_GetObjectItem(root,"songs")){
        auto uri="spotify:track:demo"+std::to_string(songs.size());auto r=itemOf(j,uri);
        TrackMeta m;m.name=r.name;m.artist=r.subtitle;m.album=js(j,"album");m.coverUrl=r.imageUrl;m.durationMs=r.durationMs;m.albumLink.name=m.album;
        browser.cache.rememberMetadata(uri,m,now);songs.push_back(r);all.push_back(uri);
    }
    cJSON_ArrayForEach(j,cJSON_GetObjectItem(root,"playlists")){
        int n=int(browser.libraryRows.size());auto uri=n?"spotify:playlist:demo"+std::to_string(n):std::string("spotify:collection:tracks");
        auto r=itemOf(j,uri);r.kind=CatalogItem::PLAYLIST;
        std::vector<std::string> ids;int from=number(j,"from"),size=number(j,"size");
        for(int i=0;i<size;i++)ids.push_back(all[(from+i)%all.size()]);
        r.size=size;
        if(n<3)browser.cache.rememberList(uri,ids,now);browser.libraryRows.push_back(std::move(r));
    }
    browser.libraryFetched=now;runtime.net.start();ui.show(what.find("library")!=std::string::npos?Ui::Library:Ui::Home);
    if(what.find("play")!=std::string::npos){
        int k=what.find("long")!=std::string::npos?12:number(root,"playing");auto &t=songs[k];
        browser.playingQueue=browser.playingOrder=all;browser.playingTitle="Liked Songs";browser.playingContext="spotify:collection:tracks";
        runtime.model.setTrack(t.name,js(cJSON_GetArrayItem(cJSON_GetObjectItem(root,"songs"),k),"album"),t.subtitle,t.imageUrl,t.durationMs,t.uri);
        runtime.model.setPosition(t.durationMs*2/5);runtime.model.setPaused(what.find("paused")!=std::string::npos);
    }
    if(what.find("search")!=std::string::npos){
        ui.show(Ui::Search);browser.isSearch=true;browser.query=browser.title="harbour";browser.searchKind=0;
        cJSON_ArrayForEach(j,cJSON_GetObjectItem(root,"found"))browser.rows.push_back(songs[j->valueint]);
        browser.total=int(browser.rows.size());
    }
    // An album from the cache; an artist as Spotify describes one.
    if(what.find("album")!=std::string::npos){
        CatalogItem a=songs[3];a.kind=CatalogItem::ALBUM;a.uri="spotify:album:demo";a.name="Paper tigers and other animals of the night";a.subtitle="The Annex, 2026";
        browser.cache.rememberList(a.uri,{all[3],all[12],all[4],all[5]},now);browser.open(a);
    }
    if(what.find("artist")!=std::string::npos){
        CatalogItem a=songs[1];a.kind=CatalogItem::ARTIST;a.uri="spotify:artist:demo";a.name="Ivo Lind";a.subtitle="Artist";
        browser.isLibrary=false;browser.isArtist=true;browser.about=a;browser.context=a.uri;browser.title=a.name;browser.rows={songs[1],songs[14]};browser.tracks={all[1],all[14]};browser.page++;
        for(int k:{1,2,4}){CatalogItem r=songs[k];r.kind=CatalogItem::ALBUM;r.uri="spotify:album:demo"+std::to_string(k);r.subtitle=k==1?"Album, 2026":"Single, 2025";r.durationMs=0;browser.rows.push_back(r);}
    }
    if(what.find("unsaved")!=std::string::npos)runtime.credentialsSaved=false;
    if(what.find("nowifi")!=std::string::npos)runtime.trouble=Runtime::NoWifi;
    if(what.find("nospotify")!=std::string::npos)runtime.trouble=Runtime::NoSpotify;
    if(what.find("saving")!=std::string::npos)runtime.wifiSaving=true;
    if(what.find("remote")!=std::string::npos){
        ConnectState s;s.valid=true;s.activeId="test-device";s.deviceName="Kitchen";s.title=songs[1].name;s.artist=songs[1].subtitle;s.imageUrl=songs[1].imageUrl;
        s.trackUri=songs[1].uri;s.playing=true;s.durationMs=songs[1].durationMs;s.positionMs=62000;s.receivedAtUs=now;runtime.connect.inject(s);
    }
    cJSON_Delete(root);return true;
}
void Devkit::step(Runtime &runtime,Browser &browser,Ui &ui,Art &art){
    uint64_t now=nowMicros();
    int before=ack;
    if(now-polled>50000){polled=now;command(runtime,browser,ui);}
    if(ack!=before||now-written>1000000){
        written=now;state(runtime,browser,ui,art);
        // Once to answer, and again when the command has had its effect.
        if(ack!=before)written=now-850000;
    }
}
#endif
