#pragma once
#include <netinet/in.h>
#include <atomic>
#include <cstdint>
// How long to sleep before asking the stack again, after `waited` microseconds.
inline uint32_t socketPause(uint64_t waited) { return waited < 800 ? 100 : waited > 160000 ? 20000 : uint32_t(waited / 8); }
// The address of a name, from memory when it is recent. False when nobody knows
// it: the name servers have 5 s, the firmware then 3, an old address serves last.
bool resolveName(const char *name, in_addr &out);
// A connected socket that does not block, or -1. A first packet that got lost is
// sent again after CONNECT_TRY_MS, not after the twelve seconds of the firmware.
int openSocket(const sockaddr_in &to);
// The attempts that openSocket needed since the last call, beyond the first ones.
unsigned takeRetries();
// The highest number the firmware gave to a socket: 64 and more are what the
// select() of the SDK could not wait for.
int highestSocket();
