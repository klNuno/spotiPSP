#pragma once
#define PSP_NET_APCTL_INFO_PRIMDNS 11
#define PSP_NET_APCTL_INFO_SECDNS 12
union SceNetApctlInfo { char primaryDns[16], secondaryDns[16]; };
int sceNetApctlGetInfo(int code, SceNetApctlInfo *info);
