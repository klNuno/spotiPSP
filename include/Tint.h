#pragma once
#include <cstdint>
// The colour a page takes from its cover, as Spotify does: the strongest one of
// the picture, dark enough for white text.
namespace Tint {
constexpr uint32_t Plain=0xff535353;            // no picture, or one without colour
// Colours are 0xAABBGGRR.
uint32_t of(const uint32_t *pixels,int count);
}
