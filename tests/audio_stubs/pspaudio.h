#pragma once
#define PSP_AUDIO_FORMAT_STEREO 0
#define PSP_AUDIO_VOLUME_MAX 32768
int sceAudioChReserve(int,int,int);
int sceAudioOutputBlocking(int,int,void *);
