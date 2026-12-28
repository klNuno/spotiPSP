// The lyrics Spotify sends, the odd ones included.
#include "Lyrics.h"
#include <cassert>
#include <cstdio>

int main(){
    for(auto bad:{"","not json","{}","[]","{\"lyrics\":3}","{\"lyrics\":{\"lines\":{}}}","{\"lyrics\":{\"syncType\":\"LINE_SYNCED\",\"lines\":[{\"startTimeMs\":\"0\",\"words\":\"\"}]}}"})
        assert(Lyrics::parse(bad).lines.empty());
    auto plain=Lyrics::parse(R"({"lyrics":{"syncType":"UNSYNCED","providerDisplayName":"Someone","lines":[{"words":"first"},{"words":""},{"words":"second"}]}})");
    assert(!plain.timed&&plain.lines.size()==2&&plain.active(9000)==-1&&plain.provider=="Someone");

    auto l=Lyrics::parse(R"({"lyrics":{"syncType":"LINE_SYNCED","lines":[
        {"startTimeMs":1000,"words":"next"},{"startTimeMs":"250","words":"begin"},{"startTimeMs":"-3","words":"no"},{"startTimeMs":"300x","words":"no"},
        {"startTimeMs":"99999999999999999999","words":"no"},{"words":"no time"},{"startTimeMs":"2000","words":"\u266a"},{"startTimeMs":"2500","words":""},
        {"startTimeMs":"3000","words":"end"},{"startTimeMs":"4000","words":""}]}})");
    assert(l.timed&&l.lines.size()==4&&l.lines[0].text=="begin"&&l.lines[2].text.empty()&&l.lines[3].text=="end");
    assert(l.active(249)==-1&&l.active(250)==0&&l.active(999)==0&&l.active(1000)==1&&l.active(2700)==2&&l.active(900000)==3);

    std::string many="{\"lyrics\":{\"syncType\":\"LINE_SYNCED\",\"lines\":[";
    for(int i=0;i<1000;i++){char s[64];snprintf(s,sizeof(s),"%s{\"startTimeMs\":\"%d\",\"words\":\"x\"}",i?",":"",i*10);many+=s;}
    assert(Lyrics::parse(many+"]}}").lines.size()==size_t(Lyrics::MostLines));
    assert(Lyrics::parse(std::string(Lyrics::MostBytes+1,' ')).lines.empty());
    puts("PASS lyrics: synced, plain, damaged, bounded");
}
