#pragma once
#include <cstdint>
#include <string>
class NetWorker;
// Is there a release of spotiPSP newer than this one? GitHub is asked once, by
// the address its page of the latest release leads to. GUI thread only.
#ifndef SPOTIPSP_VERSION
#define SPOTIPSP_VERSION "0.1.1"
#endif
class Update {
public:
    enum State { Unknown, Asking, Latest, Newer, Failed };
    explicit Update(NetWorker &n):net(n){}
    void ask();
    // Once, when nothing else needs the network any more.
    void askQuietly(){if(at==Unknown)ask();}
    State state() const {return at;}
    const std::string &version() const {return found;}      // of the newer one
    // Above 0 if `a` is newer than `b`. "v1.10" is newer than "1.9.3".
    static int compare(const std::string &a,const std::string &b);
    // The version a page of GitHub leads to, "" when there is no release yet.
    static std::string versionOf(const std::string &location);
private:
    NetWorker &net;State at=Unknown;std::string found;
};
