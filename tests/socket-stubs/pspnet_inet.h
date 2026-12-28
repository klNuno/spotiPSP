#pragma once
#include <cstddef>
#define SCE_NET_INET_POLLIN 0x0001
#define SCE_NET_INET_POLLPRI 0x0002
#define SCE_NET_INET_POLLOUT 0x0004
#define SCE_NET_INET_POLLERR 0x0008
#define SCE_NET_INET_POLLHUP 0x0010
#define SCE_NET_INET_POLLNVAL 0x0020
struct SceNetInetPollfd { int fd; short events, revents; };
int sceNetInetPoll(SceNetInetPollfd *asked, size_t count, int timeout);
int sceNetInetGetErrno();
