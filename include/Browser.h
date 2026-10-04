#pragma once
#include "Runtime.h"
#include "Catalog.h"
#include "BrowseCache.h"
#include <atomic>
#include <string>
#include <vector>
struct Browser {
    Runtime &runtime;
    std::vector<CatalogItem> rows;
    std::vector<std::string> tracks,playingQueue;
    std::string title="Library",context,playingContext,error,query;
    int selected=0,page=0,queueOffset=0,searchKind=0;
    std::atomic<unsigned> generation{0};
    bool busy=false,metadataBusy=false,isSearch=false,isLibrary=false;
    LibrarySort librarySort=LibrarySort::Spotify;
    BrowseCache cache;
    std::vector<CatalogItem> libraryRows;
    uint64_t libraryFetched=0;
    std::string librarySelection;
    bool settingsLoaded=false;
    explicit Browser(Runtime &r):runtime(r){}
    void library(bool force=false);
    void cycleSort();
    void loadSettings();
    void showLibrary();
    void showTracks(const std::vector<std::string>&);
    void open(CatalogItem);
    void search(std::string,int=0,int=0);
    void metadata(int);
    void play(int);
    void continueQueue();
    void activate();
};
