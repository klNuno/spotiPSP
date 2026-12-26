// host <image> <out>: the untouched C++ on the build machine, as the expected bytes.
#include "Ambient.h"
#include <cstdio>
#include <vector>
int main(int, char **a) {
    FILE *f = fopen(a[1], "rb"); int s[2]; if (!f || fread(s, 4, 2, f) != 2) return 1;
    std::vector<uint8_t> in(s[0] * s[1] * 4); if (fread(in.data(), 1, in.size(), f) != in.size()) return 1;
    std::vector<uint32_t> out(Ambient::Width * Ambient::Height); Ambient::wash(in.data(), s[0], s[1], out.data());
    f = fopen(a[2], "wb"); fwrite(out.data(), 4, out.size(), f); return fclose(f);
}
