#include "API.h"
#include "Utils.h"
#include <BellLogger.h>
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <cstring>

static int requests = 0;
int spclient_get(const char *, const std::string &token, uint8_t **out, long *status,
                 const char *, const std::string *, const char *) {
    assert(token == "synthetic-token");
    requests++;
    *status = 200;
    *out = static_cast<uint8_t *>(malloc(2));
    memcpy(*out, "ok", 2);
    return 2;
}

int main() {
    bell::setDefaultLogger();
    API api;
    api.set_user("synthetic-user");
    int refreshes = 0;
    bool available = false;
    api.set_refresher([&](int *expires) {
        refreshes++;
        *expires = 3600;
        return available ? "synthetic-token" : "";
    });
    assert(!api.get_rootlist().ok());
    assert(requests == 0);
    available = true;
    assert(api.get_rootlist().ok() && "Library retry must recover after initial token failure");
    assert(api.has_token());
    int before = refreshes;
    assert(api.get_rootlist().ok());
    assert(refreshes == before && requests == 2);
    puts("PASS API retry: initial token failure recovers, empty bearer never sent, cached token reused");
}
