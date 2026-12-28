#pragma once
#include <string>
#include <vector>
// The words of a song, as Spotify sends them.
struct Lyrics {
    static constexpr int MostLines=300;
    static constexpr size_t MostBytes=128*1024;
    struct Line { int startMs; std::string text; };     // "": a passage without words
    bool timed=false;
    std::string provider;
    std::vector<Line> lines;
    // The line sung at this position, -1 before the first one.
    int active(int positionMs) const;
    static Lyrics parse(const std::string &body);
};
