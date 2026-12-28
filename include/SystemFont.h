#pragma once
#include <cstdint>
namespace Draw { struct Texture; }
// The console's own fonts (flash0:/font/*.pgf), for the scripts the interface's
// typeface lacks: Greek, Cyrillic, kana, kanji, hangul. Glyphs are read from
// flash one by one, when first drawn. GUI thread only.
namespace SystemFont {
constexpr int Size=18;                       // pixels per em of every system font
struct Glyph { int16_t u,v; uint8_t w,h; int8_t dx,dy; int16_t advance; };   // advance in 1/64 px
// False if no system font has it. A glyph that has to wait for the next frame
// comes back empty, with an average advance.
bool glyph(unsigned code,Glyph &out);
const Draw::Texture &texture();
void frame();                                // before each frame
bool waiting();                              // glyphs were left out: draw again
void commit();                               // before the GE reads the texture
}
