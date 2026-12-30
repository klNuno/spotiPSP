#include <mbedtls/entropy_poll.h>
#include <mbedtls/sha512.h>
#include <pspkernel.h>
#include <psprtc.h>
#include <cstdio>
#include <cstring>
#include <mutex>

// getentropy() of the SDK is a Mersenne twister started with the time in whole
// seconds. Whoever knows when a connection began could compute its keys, and
// read the account's in it. mbedTLS draws from here instead: a pool fed by the
// microseconds nobody else sees, and kept from one start to the next.
namespace {
const char *const Saved = "random.seed";
std::mutex mutex;
unsigned char pool[64];
bool ready = false;

void hash(unsigned char *out, char use, const void *data, size_t size) {
    mbedtls_sha512_context c;
    mbedtls_sha512_init(&c);
    mbedtls_sha512_starts_ret(&c, 0);
    mbedtls_sha512_update_ret(&c, pool, sizeof(pool));
    mbedtls_sha512_update_ret(&c, reinterpret_cast<unsigned char *>(&use), 1);
    mbedtls_sha512_update_ret(&c, static_cast<const unsigned char *>(data), size);
    mbedtls_sha512_finish_ret(&c, out);
    mbedtls_sha512_free(&c);
}
void stir(const void *data, size_t size) { hash(pool, 's', data, size); }

void start() {
    unsigned char old[64];
    if (FILE *f = fopen(Saved, "rb")) {
        stir(old, fread(old, 1, sizeof(old), f));
        fclose(f);
    }
    // A short sleep ends late by what the Wi-Fi, the screen and the other
    // threads do at that moment: a few microseconds that differ each time.
    u64 ends[128];
    for (auto &end : ends) {
        sceKernelDelayThread(50);
        end = sceKernelGetSystemTimeWide();
    }
    stir(ends, sizeof(ends));
}
}  // namespace

extern "C" int mbedtls_hardware_poll(void *, unsigned char *out, size_t size, size_t *got) {
    std::lock_guard<std::mutex> guard(mutex);
    bool first = !ready;
    if (first) start();
    ready = true;
    // Since the console was switched on, and the clock on its wall.
    u64 now[2] = {u64(sceKernelGetSystemTimeWide()), 0};
    sceRtcGetCurrentTick(&now[1]);
    stir(now, sizeof(now));
    unsigned char block[64];
    if (first) {
        // Another one for the next start, before this one serves.
        hash(block, 'f', nullptr, 0);
        if (FILE *f = fopen(Saved, "wb")) {
            fwrite(block, 1, sizeof(block), f);
            fclose(f);
        }
    }
    for (size_t at = 0; at < size; at += sizeof(block)) {
        hash(block, 'o', &at, sizeof(at));
        memcpy(out + at, block, size - at < sizeof(block) ? size - at : sizeof(block));
    }
    // What was given can not be found again from the pool.
    stir(nullptr, 0);
    memset(block, 0, sizeof(block));
    *got = size;
    return 0;
}
