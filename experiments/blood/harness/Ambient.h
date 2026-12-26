#pragma once
#include <cstdint>
// The soft wash of colour behind the interface, made from a cover.
namespace Ambient {
constexpr int Width=128,Height=72;
// rgba: w x h pixels, 4 bytes each, at least 8 x 8. out: Width x Height pixels,
// red in the low byte, opaque. Integers only.
void wash(const uint8_t *rgba,int w,int h,uint32_t *out);
}
