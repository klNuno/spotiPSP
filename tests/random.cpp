// What mbedTLS draws its keys from. Each start of the program is a process.
#include <pspkernel.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <set>
#include <string>
extern "C" int mbedtls_hardware_poll(void *, unsigned char *out, size_t size, size_t *got);

static u64 clockNow = 1234567890;          // stands still: the worst case
static u64 step = 0;                       // what a sleep adds to it
u64 sceKernelGetSystemTimeWide() { return clockNow; }
int sceKernelDelayThread(unsigned) { clockNow += step; return 0; }
int sceRtcGetCurrentTick(u64 *tick) { *tick = 63900000000000000ULL + clockNow; return 0; }
extern "C" time_t time(time_t *out) { time_t t = 1798400000; if (out) *out = t; return t; }

static void check(bool ok, const char *what) { if (!ok) { fprintf(stderr, "FAIL random: %s\n", what); exit(1); } }

static std::string started(u64 at, int draws = 2) {
    int ends[2]; check(pipe(ends) == 0, "pipe");
    if (fork() == 0) {
        clockNow = at;
        for (int i = 0; i < draws; i++) {
            unsigned char b[100] = {}; size_t got = 0;
            int r = mbedtls_hardware_poll(nullptr, b, sizeof(b), &got);
            if (r || got != sizeof(b) || write(ends[1], b, sizeof(b)) != sizeof(b)) _exit(1);
        }
        _exit(0);
    }
    close(ends[1]); std::string all; char b[256]; ssize_t n;
    while ((n = read(ends[0], b, sizeof(b))) > 0) all.append(b, n);
    close(ends[0]); int status = 0; wait(&status);
    check(status == 0 && all.size() == size_t(draws) * 100, "every draw gives what was asked");
    return all;
}

int main() {
    char folder[] = "/tmp/random.XXXXXX"; check(mkdtemp(folder) && chdir(folder) == 0, "folder");
    auto a = started(1000);
    check(a.substr(0, 100) != a.substr(100), "two draws in the same second differ");
    std::set<char> seen(a.begin(), a.end());
    check(seen.size() > 90, "all of the draw is filled");
    auto b = started(1000);
    check(a != b, "two starts in the same second differ");
    check(b.find(a.substr(0, 32)) == std::string::npos, "nothing comes back");
    unlink("random.seed");
    auto c = started(1000);
    unlink("random.seed");
    check(started(1001) != c, "a microsecond changes everything");
    unlink("random.seed");
    step = 53; auto d = started(1000); step = 0;
    check(d != c, "late sleeps count");
    struct stat s{}; check(stat("random.seed", &s) == 0 && s.st_size == 64, "a new seed waits for the next start");
    std::string kept(64, 0); FILE *f = fopen("random.seed", "rb"); check(f && fread(&kept[0], 1, 64, f) == 64, "seed"); fclose(f);
    check(d.find(kept.substr(0, 16)) == std::string::npos, "the seed on the card is not what was given");
    // A card that is full or locked: no seed is kept, the numbers still come.
    unlink("random.seed"); check(mkdir("random.seed", 0700) == 0, "folder in the way");
    check(started(5000) != started(5001), "works without the card");
    rmdir("random.seed"); check(chdir("/") == 0 && rmdir(folder) == 0, "clean");
    puts("PASS random: no key twice, not in the same second, not at the next start, not without the card");
}
