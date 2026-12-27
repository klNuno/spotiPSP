#ifndef CSPOT_TASKPRIORITY_H
#define CSPOT_TASKPRIORITY_H

// A PSP runs the ready thread with the lowest number and never shares the CPU
// between equals, so every thread states its place. bell::Task cannot: it only
// knows ESP32 priorities.
enum class TaskPriority : int {
    Output = 0x12,      // feeds the audio hardware, every 23 ms
    Stack = 0x15,       // the firmware's own network threads: whoever waits for them comes after
    Receive = 0x18,     // empties the Wi-Fi socket
    Chunks = 0x1A,      // files the received audio
    Decode = 0x1C,      // Vorbis, when little is buffered
    Control = 0x1E,     // play, skip, seek
    Interface = 0x20,
    DecodeAhead = 0x24, // Vorbis, when enough is buffered
    Network = 0x28,     // TLS, JSON, covers
    Log = 0x30
};

#ifdef __PSP__
#include <pspthreadman.h>
inline int setTaskPriority(TaskPriority priority) {
    return sceKernelChangeThreadPriority(0, static_cast<int>(priority));
}
#else
inline int setTaskPriority(TaskPriority) { return 0; }
#endif

#endif
