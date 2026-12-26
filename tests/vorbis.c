// The decoder on the host: the samples the hardware test expects, then damaged
// headers and sound, which must neither crash nor write outside its memory.
#include <ivorbisfile.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct { uint8_t *data; long size, at; } file;
static size_t pull(void *out, size_t size, size_t count, void *arg) {
    long n = size * count;
    if (n > file.size - file.at) n = file.size - file.at;
    memcpy(out, file.data + file.at, n);
    file.at += n;
    return n / size;
}
static int seek(void *arg, ogg_int64_t to, int from) {
    long at = from == SEEK_SET ? to : from == SEEK_CUR ? file.at + to : file.size + to;
    if (at < 0 || at > file.size) return -1;
    file.at = at;
    return 0;
}
static int shut(void *arg) { return 0; }
static long tell(void *arg) { return file.at; }

// The checksum of HardwareTest.cpp, 0 when the file does not open.
static uint32_t decode(void) {
    static OggVorbis_File vf;
    static int16_t pcm[2048];
    uint32_t sum = 2166136261u;
    int section, holes = 0;
    long n;
    file.at = 0;
    if (ov_open_callbacks(&file, &vf, NULL, 0, (ov_callbacks){pull, seek, shut, tell}) < 0) return 0;
    while ((n = ov_read(&vf, (char *)pcm, sizeof(pcm), &section)) != 0 && holes < 1000) {
        if (n < 0) holes++;
        for (long i = 0; i < n / 2; i++) sum = (sum ^ (uint16_t)pcm[i]) * 16777619u;
    }
    ov_clear(&vf);
    return sum;
}

static uint32_t crc(const uint8_t *data, long size) {
    uint32_t r = 0;
    for (long i = 0; i < size; i++) {
        r ^= (uint32_t)data[i] << 24;
        for (int bit = 0; bit < 8; bit++) r = r << 1 ^ (r >> 31 ? 0x04c11db7 : 0);
    }
    return r;
}

int main(int argc, char **argv) {
    enum { Pages = 5, Damaged = 400 };
    uint8_t *whole = NULL;
    for (int i = 1; i + 1 < argc; i += 2) {
        FILE *in = fopen(argv[i], "rb");
        if (!in) { perror(argv[i]); return 1; }
        free(whole);
        whole = file.data = malloc(1 << 20);
        file.size = fread(whole, 1, 1 << 20, in);
        fclose(in);
        uint32_t sum = decode();
        if (sum != strtoul(argv[i + 1], NULL, 16)) {
            fprintf(stderr, "FAIL: %s decodes to 0x%08x, the hardware test expects %s\n", argv[i], sum, argv[i + 1]);
            return 1;
        }
    }

    // The second page holds the tables, the next ones sound.
    struct { long at, head, body; } page[Pages];
    long size = 0;
    for (int i = 0; i < Pages; i++) {
        page[i].at = size;
        page[i].head = 27 + whole[size + 26];
        page[i].body = 0;
        for (int s = 0; s < whole[size + 26]; s++) page[i].body += whole[size + 27 + s];
        size += page[i].head + page[i].body;
    }
    int opened = 0;
    for (int n = 0; n < Damaged; n++) {
        srand(n);
        file.data = malloc(size);
        file.size = size;
        memcpy(file.data, whole, size);
        for (int hits = 1 << rand() % 5; hits > 0; hits--) {
            int p = n % 4 ? 1 : 2 + rand() % (Pages - 2);
            file.data[page[p].at + page[p].head + rand() % page[p].body] ^= 1 << rand() % 8;
        }
        for (int p = 1; p < Pages; p++) {   // else the page is dropped before the decoder sees it
            uint8_t *start = file.data + page[p].at;
            memset(start + 22, 0, 4);
            uint32_t sum = crc(start, page[p].head + page[p].body);
            for (int b = 0; b < 4; b++) start[22 + b] = sum >> 8 * b;
        }
        opened += decode() != 0;
        free(file.data);
    }
    free(whole);
    printf("PASS vorbis: expected samples, %d damaged files, %d of them played\n", Damaged, opened);
    return 0;
}
