// The list of access points is asked for once, and each is tried in turn: with
// only the first one, a server that was down kept the player away.
#include "Session.h"
#include "ConfigJSON.h"
#include <BellLogger.h>
#include <cstdio>
#include <cstdlib>

std::shared_ptr<ConfigJSON> configMan;
char deviceId[]="test";
static int lists=0;
static std::string forced,answer="{\"accesspoint\":[\"a.test:4070\",\"b.test:443\",\"c.test:80\"]}";
std::string spotivita_ap_override(){return forced;}
std::string spotipsp_resolve(const char *){lists++;return answer;}
static void check(bool ok,const char *message){if(!ok){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}}
// The one tried by a new session, which does not get further; `login` says it did.
static std::string tried(bool login=false){
    Session session;
    PlainConnection::last.clear();
    try{session.connectWithRandomAp();}catch(const std::runtime_error&){}
    if(login){auto blob=std::make_shared<LoginBlob>();blob->authType=0;check(!session.authenticate(blob).empty(),"signed in");}
    return PlainConnection::last;
}
int main(){
    bell::setDefaultLogger();
    configMan=std::make_shared<ConfigJSON>("",nullptr);
    check(tried()=="a.test:4070"&&tried()=="b.test:443"&&lists==1,"after a failure the next one, from the same list");
    check(tried(true)=="c.test:80"&&tried()=="c.test:80"&&lists==1,"the one that worked comes first");
    check(tried()=="ap-gew1.spotify.com:4070"&&lists==1,"the known one closes the list");
    answer="<html>";
    check(tried()=="ap-gew1.spotify.com:4070"&&lists==2,"and serves when there is no list");
    forced="mine:1";
    check(tried()=="mine:1"&&lists==2,"a forced one needs no list");
    std::puts("PASS access point: one list, each in turn, the last good one first, the known one without a list");
}
