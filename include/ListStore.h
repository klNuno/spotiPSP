#pragma once
#include "Songs.h"
#include <functional>
#include <string>
#include <vector>
// What was read from Spotify, kept on the memory stick: the songs of each
// playlist opened, the library, and one file with every title met. A list is on
// screen at once and brought up to date after.
namespace ListStore {
// "" keeps nothing: an album or an artist is one short request.
std::string fileOf(const std::string &uri,const std::string &user);
bool read(const std::string &file,std::vector<Song>&,TrackOrder&);
bool write(const std::string &file,const std::vector<Song>&,TrackOrder);
void setOrder(const std::string &file,TrackOrder);

// "library", or "home" for what Home shows beside it.
bool readLibrary(const std::string &user,std::vector<CatalogItem>&,const char *which="library");
void writeLibrary(const std::string &user,const std::vector<CatalogItem>&,const char *which="library");

// Titles, on the network worker only. `found` gets those of the wanted songs,
// some at a time.
void findTitles(std::vector<SongId> wanted,const std::function<void(std::string)> &found);
void addTitles(const std::string &records);
}
