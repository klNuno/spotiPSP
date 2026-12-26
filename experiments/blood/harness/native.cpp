// Entry for the reference and for route b: plain pointers.
#include <cstdint>
extern "C" {
static uint8_t input[300 * 300 * 4] __attribute__((aligned(64)));
static uint32_t output[128 * 72] __attribute__((aligned(64)));
void wash_init(void) {}
uint8_t *wash_input(int) { return input; }
#ifdef BLOOD
#ifdef SHORT
enum { Missing = 1 };
#else
enum { Missing = 0 };
#endif
void ambient_wash_psp(const uint8_t *rgba, uint32_t bytes, uint32_t w, uint32_t h, uint32_t *out, uint32_t pixels);
uint32_t *wash_run(int w, int h) { ambient_wash_psp(input, w * (h - Missing) * 4, w, h, output, 128 * 72); return output; }
#endif
}
#ifdef NONE   // the harness alone, to subtract its size
extern "C" uint32_t *wash_run(int, int) { return output; }
#elif !defined(BLOOD)
#include "Ambient.h"
extern "C" uint32_t *wash_run(int w, int h) { Ambient::wash(input, w, h, output); return output; }
#endif
