// What the observer of the other devices does of a dealer that is quiet, asks,
// hangs up or does not answer.
#include "ConnectWatch.h"
#include "WebSocket.h"
#include "API.h"
#include <BellLogger.h>
#include <cstdio>
#include <cstdlib>
#include <deque>

static void check(bool ok,const char *message){if(!ok){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}}
static int resolved=0;
std::string spotipsp_resolve(const char *type){resolved++;check(std::string(type)=="dealer","the dealers are asked for");return "{\"dealer\":[\"a.test:443\",\"b.test:443\"]}";}
static const uint64_t Second=1000000;
static const char *Hello="{\"headers\":{\"Spotify-Connection-Id\":\"c\"},\"type\":\"message\"}";
static void run(uint64_t seconds){
    Clock::end=Clock::now+seconds*Second;Dealer::hosts.clear();Dealer::sent.clear();resolved=0;
}
int main(){
    bell::setDefaultLogger();
    API api;
    API::cluster="{\"active_device_id\":\"phone\",\"server_timestamp_ms\":\"110000\",\"devices\":{\"phone\":{\"name\":\"Phone\"}},"
        "\"player_state\":{\"track\":{\"uri\":\"spotify:track:1\"},\"timestamp\":\"100000\",\"position_as_of_timestamp\":\"5000\",\"duration\":\"200000\",\"is_playing\":true}}";
    std::deque<std::string> words;
    auto next=[&](std::string &m){if(words.empty())return 0;m=words.front();words.pop_front();return 1;};
    Dealer::answers=[&]{words={Hello};return true;};
    {
        // Ten minutes without a word but the answers to its pings.
        ConnectWatch watch(&api);size_t seen=0;run(600);
        Dealer::says=[&](std::string &m){for(;seen<Dealer::sent.size();seen++)if(Dealer::sent[seen]=="{\"type\":\"ping\"}")words.push_back("{\"type\":\"pong\"}");return next(m);};
        watch.start("this-psp");
        check(Dealer::hosts==std::vector<std::string>({"a.test"}),"a quiet websocket stays open");
        check(Dealer::sent.size()>=18&&Dealer::sent.size()<=20,"a ping each 30 s of quiet");
        auto s=watch.snapshot();
        check(s.positionMs==15000&&s.deviceName=="Phone","the position is the one of now for Spotify, not the one of the last change");
    }
    {
        ConnectWatch watch(&api);run(300);
        Dealer::says=[&](std::string &m){return next(m);};
        watch.start("this-psp");
        check(Dealer::hosts.size()>=3&&Dealer::hosts.size()<=4,"a ping without an answer means a dead link");
        check(Dealer::hosts[1]=="a.test","the dealer that held is kept");
    }
    {
        // What is asked is answered before anything else is done.
        ConnectWatch watch(&api);run(5);API::puts=0;int before=-1;
        Dealer::answers=[&]{words={"{\"type\":\"request\",\"key\":\"k\\\"1\",\"message_ident\":\"hm://connect-state/v1/player/command\"}","{\"type\":\"ping\"}",Hello};return true;};
        Dealer::says=[&](std::string &m){if(before<0&&!Dealer::sent.empty())before=API::puts;return next(m);};
        watch.start("this-psp");
        check(before==0&&Dealer::sent.size()==2&&Dealer::sent[0]=="{\"type\":\"reply\",\"key\":\"k\\\"1\",\"payload\":{\"success\":false}}","a request is answered at once, with its key");
        check(Dealer::sent[1]=="{\"type\":\"pong\"}","a ping too");
    }
    {
        // It hangs up after each cluster: the screen keeps the phone.
        ConnectWatch watch(&api);run(120);bool shown=false,lost=false;
        Dealer::answers=[&]{words={Hello};return true;};
        Dealer::says=[&](std::string &m){bool there=!watch.snapshot().activeId.empty();shown|=there;lost|=shown&&!there;return next(m)?1:-1;};
        watch.start("this-psp");
        check(shown&&!lost&&Dealer::hosts.size()>5,"the other device stays on the screen while the link comes back");
    }
    {
        // None answers: each one in turn, the known one last, then a new list, more and more slowly.
        ConnectWatch watch(&api);run(1200);
        Dealer::answers=[]{return false;};
        watch.start("this-psp");
        check(Dealer::hosts.size()>=6&&Dealer::hosts.size()<=20&&resolved>=2,"the tries grow apart");
        check(std::vector<std::string>(Dealer::hosts.begin(),Dealer::hosts.begin()+4)==std::vector<std::string>({"a.test","b.test","dealer.spotify.com","a.test"}),"another dealer each time");
    }
    std::puts("PASS connect watch: quiet websocket, dead link, answers first, position of now, state kept, another dealer");
}
