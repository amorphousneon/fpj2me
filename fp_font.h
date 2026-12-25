/*
 * fpj2me unified — fp_font.h : 8x8 glyph blitter for menu & boot screens.
 */
#ifndef FPJ2ME_FP_FONT_H
#define FPJ2ME_FP_FONT_H

#include <stdint.h>
#include "platform.h"

#define FP_FONT_W 8
#define FP_FONT_H 8

void fp_draw_char(int x, int y, int ch, uint16_t fg);
void fp_draw_text(int x, int y, const char *s, uint16_t fg);
void fp_draw_text_r(int x_right, int y, const char *s, uint16_t fg);
void fp_fill_rect(int x, int y, int w, int h, uint16_t c);
void fp_fill_rrect(int x, int y, int w, int h, uint16_t c);
void fp_draw_text_row(int x, int row, const char *s, uint16_t fg, uint16_t bg);

/* Proportional DejaVu Sans Condensed helpers (bold: 0=regular, 1=bold). */
int  fp_sans_height(void);
int  fp_sans_width(const char *s, int bold);
void fp_sans_text(int x, int y, const char *s, uint16_t fg, int bold);
void fp_sans_text_r(int x_right, int y, const char *s, uint16_t fg, int bold);
void fp_sans_text_clip(int x, int y, int max_w, const char *s, uint16_t fg, int bold);
void fp_sans_text_scroll(int x, int y, int max_w, int scroll_px, const char *s, uint16_t fg, int bold);

#endif
