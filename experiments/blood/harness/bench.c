/* Input 0: width, height (32-bit little endian), then rgba. Runs the wash once inside the
   measured region, then dumps the 128 x 72 pixels and prints the stack it touched. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
int sim_read(int, void *, int); void sim_write(const char *); void sim_start(void);
void sim_stop(const char *, int); void sim_dump(const void *, int);
void wash_init(void); uint8_t *wash_input(int bytes); uint32_t *wash_run(int w, int h);
enum { Paint = 256 * 1024 };
static __attribute__((noinline)) uint32_t *paint(void) {
  volatile uint32_t area[Paint / 4];
  for (int i = 0; i < Paint / 4; i++) area[i] = 0xa5a5a5a5u;
  uint32_t *low;
  __asm__("move %0,%1" : "=r"(low) : "r"(area) : "memory");
  return low;
}
static void number(const char *name, unsigned v) {
  char b[16]; int i = 15; b[i] = 0;
  do b[--i] = '0' + v % 10; while (v /= 10);
  sim_write(name); sim_write(b + i); sim_write("\n");
}
int main(void) {
  int size[2]; sim_read(0, size, 8);
  wash_init();
  int bytes = size[0] * size[1] * 4;
  uint8_t *in = wash_input(bytes);
  if (sim_read(0, in, bytes) != bytes) return 3;
  uint32_t *low = paint();
  sim_start(); uint32_t *out = wash_run(size[0], size[1]); sim_stop("wash", 0);
  int i = 0; while (i < Paint / 4 && low[i] == 0xa5a5a5a5u) i++;
  number("stack=", Paint - i * 4);
  sim_dump(out, 128 * 72 * 4);
  return 0;
}
