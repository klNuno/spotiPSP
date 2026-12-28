#pragma once
#include <netinet/in.h>
int sceNetResolverCreate(int *id, void *work, unsigned size);
int sceNetResolverStartNtoA(int id, const char *name, in_addr *out, unsigned timeout, int retries);
int sceNetResolverDelete(int id);
int sceNetResolverStop(int id);
