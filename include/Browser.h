#pragma once
#include "Runtime.h"
#include "Catalog.h"
#include <string>
#include <vector>
struct Browser {
    Runtime &runtime;
    std::vector<CatalogItem> rows;
    std::vector<std::string> tracks,playingQueue;
    std::string title="Library",context,playingContext,error,query;
    int selected=0,page=0,queueOffset=0,searchKind=0;
    unsigned generation=0;
    bool busy=false,isSearch=false;
    explicit Browser(Runtime &r):runtime(r){}
    void library();
    void open(CatalogItem);
    void search(std::string,int=0,int=0);
    void metadata(int);
    void play(int);
    void continueQueue();
    void activate();
};
