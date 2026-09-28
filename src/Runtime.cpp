#include "Runtime.h"
#include "Utils.h"
#include "Config.h"
#include "Login5.h"
#include <SpircController.h>
#include <Session.h>
#include <LoginBlob.h>
#include <ConfigJSON.h>
#include <BellLogger.h>
#include <curl/curl.h>
#include <cJSON.h>
#include <cstdio>
#include <cstdarg>

std::shared_ptr<ConfigJSON> configMan;
char deviceId[]=DEVICE_ID;
std::string spotivita_ap_override(){return "";}
std::string spotipsp_resolve_aps(){
    uint8_t *body=nullptr;long status=0;int n=download("https://apresolve.spotify.com/?type=accesspoint",&body,"GET","",{},&status);
    std::string result;if(n>0&&status==200)result.assign(reinterpret_cast<char*>(body),n);free(body);return result;
}
class DiskFiles : public FileHelper {
public:
    bool readFile(std::string name,std::string &out) override {
        FILE *f=fopen(name.c_str(),"rb");if(!f)return false;
        char b[4096];size_t n;out.clear();
        while((n=fread(b,1,sizeof(b),f)) && out.size()<65536)out.append(b,n);
        fclose(f);return out.size()<65536;
    }
    bool writeFile(std::string name,std::string value) override {
        std::string tmp=name+".tmp";FILE *f=fopen(tmp.c_str(),"wb");if(!f)return false;
        bool ok=fwrite(value.data(),1,value.size(),f)==value.size();ok=fclose(f)==0&&ok;
        if(ok){remove(name.c_str());ok=rename(tmp.c_str(),name.c_str())==0;}return ok;
    }
};
class FileLogger : public bell::AbstractLogger {
    void emit(const char *level,const char *fmt,va_list ap){char b[768];vsnprintf(b,sizeof(b),fmt,ap);logLine("%s %s",level,b);}
public:
    void debug(std::string,int,std::string,const char *fmt,...) override {va_list ap;va_start(ap,fmt);emit("D",fmt,ap);va_end(ap);}
    void info(std::string,int,std::string,const char *fmt,...) override {va_list ap;va_start(ap,fmt);emit("I",fmt,ap);va_end(ap);}
    void error(std::string,int,std::string,const char *fmt,...) override {va_list ap;va_start(ap,fmt);emit("E",fmt,ap);va_end(ap);}
};
void Runtime::start(){
    bell::bellGlobalLogger=std::make_shared<FileLogger>();
    if(!start_pthread(run,this,512*1024))status=-4;
}
void Runtime::command(std::function<void(SpircController&)> fn){
    if(status<2)return;
    std::lock_guard<std::mutex> g(commandsMutex);if(commands.size()<32)commands.push_back(std::move(fn));
}
void Runtime::play(std::vector<std::string> tracks,std::string context,int index,bool more){
    command([tracks=std::move(tracks),context,index,more](SpircController &p){p.playTracks(tracks,context,index,more);});
}
void Runtime::quality(int value){
    if(value!=96&&value!=160)return;
    command([this,value](SpircController &){configMan->format=value==96?AudioFormat_OGG_VORBIS_96:AudioFormat_OGG_VORBIS_160;configMan->save();bitrate=value;});
}
void *Runtime::run(void *arg){
    auto &r=*static_cast<Runtime*>(arg);
    if(!init_network()){r.status=-1;return nullptr;}
    curl_global_init(CURL_GLOBAL_DEFAULT);
    auto files=std::make_shared<DiskFiles>();
    configMan=std::make_shared<ConfigJSON>("config.json",files);
    configMan->deviceName=DEVICE_NAME;configMan->volume=65535;configMan->format=AudioFormat_OGG_VORBIS_96;
    configMan->load();configMan->deviceName=DEVICE_NAME;configMan->volume=65535;
    if(configMan->format!=AudioFormat_OGG_VORBIS_160)configMan->format=AudioFormat_OGG_VORBIS_96;
    r.bitrate=configMan->format==AudioFormat_OGG_VORBIS_160?160:96;
    std::string raw;
    if(!files->readFile("authBlob.json",raw)){r.status=-2;logLine("credentials missing");return nullptr;}
    cJSON *json=cJSON_Parse(raw.c_str());
    bool valid=json&&cJSON_IsString(cJSON_GetObjectItem(json,"username"))&&cJSON_IsString(cJSON_GetObjectItem(json,"authData"));
    cJSON_Delete(json);if(!valid){r.status=-2;logLine("invalid credentials format");return nullptr;}
    auto blob=std::make_shared<LoginBlob>();blob->loadJson(raw);raw.clear();
    std::unique_ptr<Session> session;
    r.status=1;
    for(int attempt=0;attempt<3;attempt++){
        try{session=std::make_unique<Session>();session->connectWithRandomAp();auto token=session->authenticate(blob);if(token.empty())throw std::runtime_error("credentials rejected");break;}
        catch(const std::exception &e){logLine("login attempt failed: %s",e.what());session.reset();sceKernelDelayThread(2000000);}
    }
    if(!session){r.status=-3;return nullptr;}
    files->writeFile("authBlob.json",blob->toJson());
    r.audio=std::make_shared<PspAudio>();
    auto mercury=std::make_shared<MercuryManager>(std::move(session));mercury->startTask();
    while(!mercury->isRunning)sceKernelDelayThread(10000);
    auto player=std::make_shared<SpircController>(mercury,blob->username,r.audio);
    player->flushAudio=[&r]{r.audio->flush();};
    player->queueEnded=[&r]{r.queueEnded=true;};
    player->setEventHandler([&r](CSpotEvent &e){
        switch(e.eventType){
        case CSpotEventType::TRACK_INFO:
            if(auto t=std::get_if<TrackInfo>(&e.data)){r.model.setTrack(t->name,t->album,t->artist,t->imageUrl,t->duration,"spotify:track:"+spotify_hex_to_base62(t->gid));logLine("track loaded duration=%d",t->duration);}break;
        case CSpotEventType::PLAY_PAUSE:if(auto p=std::get_if<bool>(&e.data)){r.audio->setPaused(*p);r.model.setPaused(*p);logLine("paused=%d",*p);}break;
        case CSpotEventType::SEEK:if(auto p=std::get_if<int>(&e.data))r.model.setPosition(*p);break;
        case CSpotEventType::LOAD:r.model.setPosition(0);r.model.setLoading(true);break;
        case CSpotEventType::PLAYBACK_START:r.model.setPosition(0);r.model.setLoading(false);logLine("playback started");break;
        case CSpotEventType::LOAD_FAILED:
            if(auto code=std::get_if<int>(&e.data)){r.model.setLoading(false);r.model.setError("Audio key refused ("+std::to_string(*code)+"). Select a track to retry.");logLine("playback load failed code=%d",*code);}break;
        default:break;
        }
    });
    mercury->reconnectedCallback=[&r,player]{player->subscribe();r.command([](SpircController &p){p.reloadAfterReconnect();});};
    r.status=2;logLine("cspot ready");
    r.api.set_user(blob->username);
    r.api.set_refresher([blob](int *expires){return login5_get_access_token(CLIENT_ID_ANDROID,DEVICE_ID,USER_AGENT,blob->username,blob->authData,expires);});
    int expires=0;auto token=login5_get_access_token(CLIENT_ID_ANDROID,DEVICE_ID,USER_AGENT,blob->username,blob->authData,&expires);
    if(!token.empty()){r.api.set_token(token,expires);logLine("API ready");}
    r.net.start();r.connect.start();r.status=3;
    for(;;){
        try{
            std::deque<std::function<void(SpircController&)>> cmds;
            {std::lock_guard<std::mutex> g(r.commandsMutex);cmds.swap(r.commands);}
            for(auto &fn:cmds)fn(*player);
            mercury->updateQueue();
        }catch(const std::exception &e){logLine("player: %s",e.what());}
        sceKernelDelayThread(10000);
    }
}
