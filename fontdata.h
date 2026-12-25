#ifndef FONTDATA_H
#define FONTDATA_H
#include <stdint.h>
typedef struct { uint8_t adv, w, h; int8_t xo, yo; uint16_t off; } Glyph;
typedef struct { uint8_t height, ascent; const Glyph *g; const uint8_t *bits; } FontData;
extern const FontData fp_fonts[6];  /* [bold*3 + size], size 0=small 1=medium 2=large; glyphs 32..255 */
#endif
