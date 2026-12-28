#include "ApResolve.h"
#include <algorithm>
#include <cJSON.h>
#include "Logger.h"

std::string spotipsp_resolve(const char *type);   // Runtime.cpp: the answer of apresolve.spotify.com

std::vector<std::string> resolveServers(const char *type, const char *known)
{
    std::vector<std::string> servers;
    auto root = cJSON_Parse(spotipsp_resolve(type).c_str());
    cJSON *item;
    cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(root, type))
        if (cJSON_IsString(item) && servers.size() < 6) servers.push_back(item->valuestring);
    cJSON_Delete(root);
    if (servers.empty()) CSPOT_LOG(error, "apresolve gave no %s, using %s", type, known);
    if (std::find(servers.begin(), servers.end(), known) == servers.end()) servers.push_back(known);
    return servers;
}
