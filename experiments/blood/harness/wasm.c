/* Route a: the module from wasm2c, its runtime (one static memory, one trap) and the entry. */
#include "ambient.h"
#include <stdlib.h>
#include <string.h>
#ifndef PAGES
#define PAGES 8
#endif
static uint8_t memory[PAGES * 65536] __attribute__((aligned(64)));
static wasm_rt_funcref_t table[8];
static w2c_ambient m;
static u32 in, out;
bool wasm_rt_is_initialized(void) { return true; }
void wasm_rt_trap(wasm_rt_trap_t code) { __asm__ volatile("break"); for (;;) (void)code; }
void wasm_rt_allocate_memory(wasm_rt_memory_t *p, uint64_t pages, uint64_t max, bool is64, uint32_t page) {
  if (pages > PAGES) wasm_rt_trap(WASM_RT_TRAP_OOB);
  memset(p, 0, sizeof *p); p->data = memory; p->pages = pages; p->max_pages = PAGES; p->size = pages * page; p->page_size = page; p->is64 = is64; (void)max;
}
uint64_t wasm_rt_grow_memory(wasm_rt_memory_t *p, uint64_t more) {
  uint64_t old = p->pages; if (old + more > PAGES) return (uint64_t)-1;
  p->pages += more; p->size = p->pages * p->page_size; return old;
}
void wasm_rt_free_memory(wasm_rt_memory_t *p) { (void)p; }
void wasm_rt_allocate_funcref_table(wasm_rt_funcref_table_t *t, uint32_t n, uint32_t max) { if (n > 8) wasm_rt_trap(WASM_RT_TRAP_OOB); t->data = table; t->size = n; t->max_size = max; }
void wasm_rt_free_funcref_table(wasm_rt_funcref_table_t *t) { (void)t; }
void wash_init(void) { wasm2c_ambient_instantiate(&m); out = w2c_ambient_blood_alloc(&m, 128 * 72 * 4, 16); }
uint8_t *wash_input(int bytes) { in = w2c_ambient_blood_alloc(&m, bytes, 16); return m.w2c_memory.data + in; }
uint32_t *wash_run(int w, int h) { w2c_ambient_ambient_wash(&m, in, w * h * 4, w, h, out, 128 * 72); return (uint32_t *)(m.w2c_memory.data + out); }
