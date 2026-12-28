#include "Lyrics.h"
#include <cJSON.h>
#include <algorithm>
#include <cstdlib>

Lyrics Lyrics::parse(const std::string &body){
    Lyrics out;if(body.empty()||body.size()>MostBytes)return out;
    cJSON *root=cJSON_Parse(body.c_str());if(!root)return out;
    auto lyrics=cJSON_GetObjectItem(root,"lyrics"),type=cJSON_GetObjectItem(lyrics,"syncType"),from=cJSON_GetObjectItem(lyrics,"providerDisplayName");
    out.timed=cJSON_IsString(type)&&std::string(type->valuestring)=="LINE_SYNCED";
    if(cJSON_IsString(from))out.provider=from->valuestring;
    bool words=false;cJSON *row;
    cJSON_ArrayForEach(row,cJSON_GetObjectItem(lyrics,"lines")){
        auto text=cJSON_GetObjectItem(row,"words"),start=cJSON_GetObjectItem(row,"startTimeMs");
        if(!cJSON_IsString(text)||int(out.lines.size())>=MostLines)continue;
        long ms=0;
        if(out.timed){
            // A string most of the time.
            if(cJSON_IsString(start)){char *end;ms=strtol(start->valuestring,&end,10);if(end==start->valuestring||*end)continue;}
            else if(cJSON_IsNumber(start))ms=start->valueint;
            else continue;
            if(ms<0||ms>24*3600*1000)continue;
        }
        std::string line=text->valuestring;if(line=="\u266a")line.clear();
        // Two silent lines are one.
        if(line.empty()&&(!out.timed||(!out.lines.empty()&&out.lines.back().text.empty())))continue;
        words|=!line.empty();out.lines.push_back({int(ms),std::move(line)});
    }
    cJSON_Delete(root);
    std::stable_sort(out.lines.begin(),out.lines.end(),[](const Line &a,const Line &b){return a.startMs<b.startMs;});
    while(!out.lines.empty()&&out.lines.back().text.empty())out.lines.pop_back();       // the end of the song
    if(!words)out.lines.clear();
    return out;
}
int Lyrics::active(int positionMs) const {
    if(!timed)return -1;
    auto at=std::upper_bound(lines.begin(),lines.end(),positionMs,[](int t,const Line &l){return t<l.startMs;});
    return int(at-lines.begin())-1;
}
