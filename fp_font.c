/*
 * fpj2me unified — fp_font.c : 8x8 glyph blitter into fp_menu_fb (any WxH).
 */
#include "fp_font.h"
#include "fontdata.h"
#include "vendor/font8x8.h"

void fp_draw_char(int x, int y, int ch, uint16_t fg)
{
    if (!fp_menu_fb) return;
    if (ch < 32 || ch > 127) ch = '?';
    const unsigned char *g = font8x8[ch - 32];
    for (int r = 0; r < FP_FONT_H; r++, y++) {
        if (y < 0 || y >= fp_menu_h) continue;
        uint8_t bits = g[r];
        uint16_t *px = fp_menu_fb + y * fp_menu_w + x;
        for (int c = 0; c < FP_FONT_W; c++, bits <<= 1, px++) {
            int sx = x + c;
            if (sx < 0 || sx >= fp_menu_w) continue;
            if (bits & 0x80) *px = fg;
        }
    }
}

void fp_draw_text(int x, int y, const char *s, uint16_t fg)
{
    if (!s) return;
    for (; *s; s++, x += FP_FONT_W) fp_draw_char(x, y, *(const uint8_t *)s, fg);
}

void fp_fill_rect(int x, int y, int w, int h, uint16_t c)
{
    if (!fp_menu_fb) return;
    int x0 = x < 0 ? 0 : x, x1 = x + w;
    int y0 = y < 0 ? 0 : y, y1 = y + h;
    if (x1 > fp_menu_w) x1 = fp_menu_w;
    if (y1 > fp_menu_h) y1 = fp_menu_h;
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *px = fp_menu_fb + yy * fp_menu_w;
        for (int xx = x0; xx < x1; xx++) px[xx] = c;
    }
}

void fp_draw_text_row(int x, int row, const char *s, uint16_t fg, uint16_t bg)
{
    int y = row * FP_FONT_H;
    fp_fill_rect(0, y, fp_menu_w, FP_FONT_H, bg);
    fp_draw_text(x, y, s, fg);
}

void fp_draw_text_r(int x_right, int y, const char *s, uint16_t fg)
{
    int n = 0;
    while (s[n]) n++;
    fp_draw_text(x_right - n * FP_FONT_W, y, s, fg);
}

void fp_fill_rrect(int x, int y, int w, int h, uint16_t c)
{
    if (!fp_menu_fb || w <= 0 || h <= 0) return;
    if (h < 3 || w < 3) { fp_fill_rect(x, y, w, h, c); return; }
    fp_fill_rect(x + 1, y, w - 2, 1, c);
    fp_fill_rect(x, y + 1, w, h - 2, c);
    fp_fill_rect(x + 1, y + h - 1, w - 2, 1, c);
}

static const FontData *sans_font(int bold)
{
    return &fp_fonts[bold ? 3 : 0];
}

int fp_sans_height(void)
{
    return (int)fp_fonts[0].height;
}

int fp_sans_width(const char *s, int bold)
{
    const FontData *f = sans_font(bold);
    int w = 0;
    if (!s) return 0;
    for (; *s; s++) {
        unsigned ch = (unsigned char)*s;
        if (ch < 32 || ch > 255) ch = '?';
        w += (int)f->g[ch - 32].adv;
    }
    return w;
}

static int sans_draw_glyph(const FontData *f, int x, int y, unsigned ch, uint16_t fg)
{
    const Glyph *g;
    int bs, r, c;
    if (ch < 32 || ch > 255) ch = '?';
    g = &f->g[ch - 32];
    bs = (g->w + 7) >> 3;
    for (r = 0; r < g->h; r++) {
        int yy = y + g->yo + r;
        if (yy < 0 || yy >= fp_menu_h) continue;
        for (c = 0; c < g->w; c++) {
            int xx = x + g->xo + c;
            if (xx < 0 || xx >= fp_menu_w) continue;
            if (f->bits[g->off + r * bs + (c >> 3)] & (0x80u >> (c & 7)))
                fp_menu_fb[yy * fp_menu_w + xx] = fg;
        }
    }
    return (int)g->adv;
}

void fp_sans_text(int x, int y, const char *s, uint16_t fg, int bold)
{
    const FontData *f = sans_font(bold);
    if (!fp_menu_fb || !s) return;
    for (; *s; s++)
        x += sans_draw_glyph(f, x, y, (unsigned char)*s, fg);
}

void fp_sans_text_r(int x_right, int y, const char *s, uint16_t fg, int bold)
{
    fp_sans_text(x_right - fp_sans_width(s, bold), y, s, fg, bold);
}

static int sans_draw_glyph_xclip(const FontData *f, int x, int y, unsigned ch, uint16_t fg, int clip_x0, int clip_x1)
{
    const Glyph *g;
    int bs, r, c;
    if (ch < 32 || ch > 255) ch = '?';
    g = &f->g[ch - 32];
    if (x + g->xo + g->w <= clip_x0 || x + g->xo >= clip_x1) return (int)g->adv;
    bs = (g->w + 7) >> 3;
    for (r = 0; r < g->h; r++) {
        int yy = y + g->yo + r;
        if (yy < 0 || yy >= fp_menu_h) continue;
        for (c = 0; c < g->w; c++) {
            int xx = x + g->xo + c;
            if (xx < clip_x0 || xx >= clip_x1) continue;
            if (f->bits[g->off + r * bs + (c >> 3)] & (0x80u >> (c & 7)))
                fp_menu_fb[yy * fp_menu_w + xx] = fg;
        }
    }
    return (int)g->adv;
}

void fp_sans_text_scroll(int x, int y, int max_w, int scroll_px, const char *s, uint16_t fg, int bold)
{
    const FontData *f = sans_font(bold);
    int clip_x0, clip_x1, cx;
    if (!fp_menu_fb || !s || max_w <= 0) return;
    clip_x0 = x < 0 ? 0 : x;
    clip_x1 = x + max_w;
    if (clip_x1 > fp_menu_w) clip_x1 = fp_menu_w;
    if (clip_x0 >= clip_x1) return;
    cx = x - (scroll_px > 0 ? scroll_px : 0);
    for (; *s; s++) {
        if (cx >= clip_x1) break;
        cx += sans_draw_glyph_xclip(f, cx, y, (unsigned char)*s, fg, clip_x0, clip_x1);
    }
}

void fp_sans_text_clip(int x, int y, int max_w, const char *s, uint16_t fg, int bold)
{
    const FontData *f = sans_font(bold);
    int ell_w, used = 0;
    if (!fp_menu_fb || !s || max_w <= 0) return;
    if (fp_sans_width(s, bold) <= max_w) {
        fp_sans_text(x, y, s, fg, bold);
        return;
    }
    ell_w = (int)f->g['.' - 32].adv * 2;
    if (max_w < ell_w) {
        int dot_w = (int)f->g['.' - 32].adv;
        if (max_w >= dot_w) sans_draw_glyph(f, x, y, '.', fg);
        return;
    }
    for (; *s; s++) {
        unsigned ch = (unsigned char)*s;
        int adv = (ch < 32 || ch > 255) ? (int)f->g['?' - 32].adv : (int)f->g[ch - 32].adv;
        if (used + adv + ell_w > max_w) {
            x += sans_draw_glyph(f, x, y, '.', fg);
            sans_draw_glyph(f, x, y, '.', fg);
            return;
        }
        x += sans_draw_glyph(f, x, y, ch, fg);
        used += adv;
    }
}
