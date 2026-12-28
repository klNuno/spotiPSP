#ifndef APRESOLVE_H
#define APRESOLVE_H

#include <string>
#include <vector>

// The servers Spotify proposes, best first, as host:port. `type` is
// "accesspoint" or "dealer". Never empty: `known` comes last, for the day the
// list cannot be had.
std::vector<std::string> resolveServers(const char *type, const char *known);

#endif
