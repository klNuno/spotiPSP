#ifndef BELL_FLOATS_H
#define BELL_FLOATS_H

// A PSP starts every thread with traps on a float that is invalid, divided by
// zero or out of bounds: the program ends there. Nothing here is worth that, so
// each thread turns them off first, and has the numbers too small for the
// processor count as zero.
namespace bell {
#ifdef __PSP__
inline unsigned floatControl() {
    unsigned fpu;
    asm volatile("cfc1 %0,$31" : "=r"(fpu));
    return fpu;
}
inline void calmFloats() {
    asm volatile("ctc1 %0,$31" ::"r"((floatControl() & ~0xf80u) | 1u << 24));
}
#else
inline void calmFloats() {}
#endif
}

#endif
