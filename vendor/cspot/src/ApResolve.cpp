#include "ApResolve.h"
#include <memory>
#include <vector>
#include <string>
#include <iostream>
#include <ctype.h>
#include <cstring>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <netinet/in.h>
#include <unistd.h>
#include <sstream>
#include <fstream>
#include "Logger.h"
#include <cJSON.h>
#include <ConfigJSON.h>
#include <random>

ApResolve::ApResolve() {}

std::string spotipsp_resolve_aps();
std::string ApResolve::getApList(){ return spotipsp_resolve_aps(); }

// Fallback AP used when apresolve is unreachable. On Vita gethostbyname for
// apresolve.spotify.com can fail right after a reconnect tears the socket down;
// throwing there aborts the whole reconnect. This known-good AP lets the session
// (re)connect directly instead of giving up.
#define AP_FALLBACK "ap-gew1.spotify.com:4070"

// main.cpp: in devkit builds, the AP named in ux0:data/cspot/ap_override, read
// on every connection (a name that does not resolve plays a network loss).
std::string spotivita_ap_override();

std::string ApResolve::fetchFirstApAddress()
{
    std::string forced = spotivita_ap_override();
    if (!forced.empty())
    {
        return forced;
    }
    if (configMan->apOverride != "")
    {
        return configMan->apOverride;
    }

    try
    {
        // Fetch json body
        auto jsonData = getApList();

        auto root = cJSON_Parse(jsonData.c_str());
        if (root == NULL)
        {
            throw std::runtime_error("invalid JSON response");
        }

        // Spotify renamed the key from "ap_list" to "accesspoint"; accept both.
        auto apList = cJSON_GetObjectItemCaseSensitive(root, "ap_list");
        if (!cJSON_IsArray(apList))
        {
            apList = cJSON_GetObjectItemCaseSensitive(root, "accesspoint");
        }

        if (!cJSON_IsArray(apList) || cJSON_GetArraySize(apList) == 0)
        {
            cJSON_Delete(root);
            throw std::runtime_error("no access point in response");
        }

        auto firstAp = cJSON_GetArrayItem(apList, 0);
        if (!cJSON_IsString(firstAp) || firstAp->valuestring == NULL)
        {
            cJSON_Delete(root);
            throw std::runtime_error("malformed access point entry");
        }
        auto data = std::string(firstAp->valuestring);
        cJSON_Delete(root);
        return data;
    }
    catch (const std::exception &e)
    {
        CSPOT_LOG(error, "apresolve failed (%s), using %s", e.what(), AP_FALLBACK);
        return AP_FALLBACK;
    }
}

