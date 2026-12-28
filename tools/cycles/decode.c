/* Decodes an Ogg Vorbis file through the player's Tremor and reports the cost
 * per second of audio, setup included separately. */
#include <ivorbisfile.h>
#include <stdlib.h>
#include <string.h>
int sim_read(int, void *, int); void sim_write(const char *); void sim_start(void); void sim_stop(const char *, int); void sim_dump(const void *, int);
static char *data; static long size, at;
static size_t rd(void *p, size_t s, size_t n, void *c) { long k = s * n; (void)c; if (k > size - at) k = size - at; memcpy(p, data + at, k); at += k; return k; }
static int sk(void *c, ogg_int64_t o, int w) { (void)c; at = w == 0 ? o : w == 1 ? at + o : size + o; return 0; }
static int cl(void *c) { (void)c; return 0; }
static long tl(void *c) { (void)c; return at; }
static void number(const char *name, unsigned v, int base) {
  char b[24]; int i = 23; b[i] = 0; b[--i] = '\n';
  do { b[--i] = "0123456789abcdef"[v % base]; v /= base; } while (v);
  sim_write(name); sim_write(b + i);
}
int main(void) {
  static OggVorbis_File vf; static char pcm[4096] __attribute__((aligned(64))); int section = 0; long n; unsigned hash = 2166136261u, bytes = 0, holes = 0;
  ov_callbacks io = {rd, sk, cl, tl};
  data = malloc(8 << 20); size = sim_read(0, data, 8 << 20);
  sim_start(); if (ov_open_callbacks(&vf, &vf, NULL, 0, io) < 0) { sim_write("open failed\n"); return 1; } sim_stop("open", 0);
  /* The checksum is taken outside the measured region. */
  for (;;) {
    static short *all; static unsigned cap;
    if (!all) { cap = 14 << 20; all = malloc(cap); sim_start(); }
    n = ov_read(&vf, pcm, sizeof(pcm), &section);
    if (n < 0) { holes++; continue; }
    if (!n || bytes + n > cap) { unsigned i; sim_stop("decode", bytes / 176.4); sim_dump(all, bytes); for (i = 0; i < bytes / 2; i++) hash = (hash ^ (unsigned short)all[i]) * 16777619u; break; }
    memcpy((char *)all + bytes, pcm, n); bytes += n;
  }
  number("holes=", holes, 10); number("pcm_bytes=", bytes, 10); number("checksum=", hash, 16);
  return 0;
}
