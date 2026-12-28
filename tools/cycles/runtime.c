/* The few services a program needs inside the cycle simulator. */
#include <stddef.h>
#include <string.h>
static int call(int n, int a, int b, int c) {
  register int v0 __asm__("$2") = n, a0 __asm__("$4") = a, a1 __asm__("$5") = b, a2 __asm__("$6") = c;
  __asm__ volatile("syscall" : "+r"(v0) : "r"(a0), "r"(a1), "r"(a2) : "memory", "$3", "$8", "$9", "$10", "$11", "$12", "$13", "$14", "$15", "$24", "$25");
  return v0;
}
int sim_read(int input, void *p, int n) { return call(1, input, (int)p, n); }
void sim_write(const char *s) { call(2, (int)s, strlen(s), 0); }
void sim_start(void) { call(3, 0, 0, 0); }
void sim_stop(const char *name, int ms) { call(4, (int)name, ms, 0); }
void sim_dump(const void *p, int n) { call(6, (int)p, n, 0); }
void _exit(int code) { call(5, code, 0, 0); for (;;) {} }
void abort(void) { _exit(9); }
static char arena[40 << 20] __attribute__((aligned(16)));
static size_t used;
void *malloc(size_t n) {
  size_t *p; n = (n + 31) & ~(size_t)15;
  if (used + n > sizeof(arena)) return NULL;
  p = (size_t *)(arena + used); used += n; p[0] = n - 16; return p + 4;
}
void free(void *p) { (void)p; }
void *calloc(size_t a, size_t b) { void *p = malloc(a * b); if (p) memset(p, 0, a * b); return p; }
void *realloc(void *p, size_t n) {
  void *q = malloc(n);
  if (p && q) { size_t old = ((size_t *)p)[-4]; memcpy(q, p, old < n ? old : n); }
  return q;
}
int main(void);
void _start(void) { _exit(main()); }
