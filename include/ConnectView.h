#pragma once
#include <cstdint>
#include <string>

// What Spotify Connect says the account is playing, on any device, this PSP
// included. Filled from the cluster that connect-state sends.
struct ConnectState {
    bool valid = false;            // a cluster arrived
    std::string activeId;          // active device, "" when none
    std::string deviceName;        // its name
    std::string deviceType;        // "SMARTPHONE", "COMPUTER", ...
    std::string trackUri;
    std::string title;             // from the cluster, may be empty
    std::string artist;
    std::string imageUrl;          // https://i.scdn.co/image/<hex>, or ""
    int durationMs = 0;
    int volume = -1;               // of the active device, 0..65535, -1 unknown
    int64_t positionMs = 0;        // at receivedAtUs
    bool playing = false;          // playing and not paused
    uint64_t receivedAtUs = 0;     // process time the state was received
    std::string devices;           // "id=name/type, ..." (devkit)
    unsigned version = 0;          // bumped on each change
};

// Those states, and what this PSP knows before Spotify says it. Spotify is a
// second or two late, and silent while its link is down: a song started here
// was taken for one that plays on the phone, so the buttons went there, or the
// PSP stopped by itself. The caller holds a lock and gives the time.
class ConnectView {
    ConnectState state,held;
    std::string own;
    uint64_t claimedAt=0,lostAt=0;
    bool holding=false,frozen=false;
    // Signed: another thread may write a date between the reading of the clock and the lock.
    static bool within(uint64_t span,uint64_t since,uint64_t now){return int64_t(now-since)<int64_t(span);}
    void show(ConnectState s){s.version=state.version+1;state=std::move(s);}
public:
    static constexpr uint64_t Claim=6000000,Silence=20000000;
    explicit ConnectView(std::string own):own(std::move(own)){}
    void mine(const std::string &id){own=id;}
    // Music starts here. What names another device was sent before, unless it lasts.
    void claim(uint64_t now){
        if(frozen||state.activeId==own)return;
        ConnectState s;s.valid=true;s.activeId=own;s.playing=true;s.receivedAtUs=now;
        show(std::move(s));holding=false;claimedAt=now;
    }
    void apply(ConnectState s,uint64_t now){
        lostAt=0;if(frozen)return;
        holding=claimedAt&&within(Claim,claimedAt,now)&&s.activeId!=own;
        if(holding){held=std::move(s);return;}
        claimedAt=0;show(std::move(s));
    }
    const ConnectState &look(uint64_t now){
        if(holding&&!within(Claim,claimedAt,now)){holding=false;claimedAt=0;show(std::move(held));}
        // Nobody knows any more what the other device does: the buttons are for here.
        if(lostAt&&!within(Silence,lostAt,now)&&state.valid&&!frozen){lostAt=0;show({});}
        return state;
    }
    void lost(uint64_t now){holding=false;if(!lostAt)lostAt=now;}
    // What the other device will do, shown at once.
    void expect(const std::string &action,int64_t value,uint64_t now){
        if(!state.valid)return;
        if(state.playing)state.positionMs+=int64_t(now-state.receivedAtUs)/1000;
        state.receivedAtUs=now;
        if(action=="pause")state.playing=false;else if(action=="resume")state.playing=true;else if(action=="seek_to")state.positionMs=value;
    }
    // Test states, held against what Spotify says (devkit).
    void freeze(ConnectState s){show(std::move(s));frozen=true;}
    void thaw(){show({});frozen=false;}
};
