#pragma once
#include <cstdint>
// Small covers kept on the memory stick between launches: 1,024 of them in one
// file of 3.1 MB that grows as they come. Network worker only.
namespace ThumbCache {
constexpr int Count=1024,Pixels=32*32;
bool read(uint32_t key,uint32_t *out);
void write(uint32_t key,const uint32_t *image);
}
