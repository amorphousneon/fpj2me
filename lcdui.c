/* lcdui.c - native 2D graphics for javax.microedition.lcdui (RGB565 surfaces), PNG, fonts, screen scaling. */
#include "vm.h"
#include "fontdata.h"
#include "fpmath.h"
#ifdef FPMATH_PC
#include <math.h>
#endif

/* ---- platform hooks (phone: main.c, PC: host_main.c) ---- */
uint16_t *plat_fb(int *w, int *h);        /* LCD framebuffer */
int plat_flip(void);                      /* start LCD refresh; 0 = done, >0 = ms to wait before retrying */
int plat_key_poll(int *code, int *down);  /* raw phone key codes; 1 if an event was returned */
int plat_ready(void);                     /* 0 = a frame may be drawn now, else ms to wait */
const char *fs_dir = "";
const char *fs_prefix = "";                  /* file-name prefix (used when per-game folders are unavailable) */
int fs_83 = 0;                               /* 1 = FAT card: only 8.3 file names work */
/* Make a FAT-safe 8-character name: upper-case letters/digits/_, long names become 6 chars + 2 hash chars.
   (Legacy: only used to find data written by older versions that had no long file name support.) */
void fs_short83(const char *in, char *out) {
    char t[72]; int n = 0; uint32_t h = 2166136261u;
    for (; *in && n < 64; in++) {
        unsigned c = (unsigned char)*in; h = (h ^ c) * 16777619u;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) c = '_';
        t[n++] = (char)c;
    }
    t[n] = 0;
    if (n == 0) { out[0] = '_'; out[1] = 0; return; }
    if (n <= 8) { memcpy(out, t, n + 1); return; }
    memcpy(out, t, 6);
    { const char *b = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"; out[6] = b[h % 36]; out[7] = b[(h / 36) % 36]; out[8] = 0; }
}
/* Long file name for the FAT card: keeps the readable name, replaces characters FAT cannot store with '_',
   and shortens very long names (first 56 chars + 2 hash chars) so the whole name stays below 64 chars. */
void fs_longname(const char *in, char *out) {
    int n = 0; uint32_t h = 2166136261u; const char *p;
    for (p = in; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
    for (; *in && n < 56; in++) {
        unsigned c = (unsigned char)*in;
        if (c < 32 || c >= 127 || strchr("\\/:*?\"<>|", (int)c)) c = '_';
        out[n++] = (char)c;
    }
    if (*in) { const char *b = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"; out[n++] = b[h % 36]; out[n++] = b[(h / 36) % 36]; }
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '.')) n--;
    while (n > 0 && out[0] == ' ') { memmove(out, out + 1, n); n--; }
    if (!n) out[n++] = '_';
    out[n] = 0;
}                  /* prefix for saved-data (RMS) files */

typedef uint16_t px_t;
#define ARR16(r) ((px_t *)(OW(r) + 2))
#define ARR8(r) ((uint8_t *)(OW(r) + 2))
#define ARR32(r) ((int32_t *)(OW(r) + 2))
#define ALEN(r) ((int)OW(r)[1])

static inline px_t rgb565(uint32_t c) { return (px_t)(((c >> 8) & 0xf800) | ((c >> 5) & 0x07e0) | ((c >> 3) & 0x1f)); }
static inline uint32_t rgb888(px_t p) {
    uint32_t r = p >> 11, g = (p >> 5) & 63, b = p & 31;
    return ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}
static inline px_t blend565(px_t d, px_t s, unsigned a) { /* a: 0..255 */
    unsigned ia = 255 - a;
    unsigned dr = d >> 11, dg = (d >> 5) & 63, db = d & 31, sr = s >> 11, sg = (s >> 5) & 63, sb = s & 31;
    return (px_t)((((dr * ia + sr * a) / 255) << 11) | (((dg * ia + sg * a) / 255) << 5) | ((db * ia + sb * a) / 255));
}
#define NPE(x) do { if (!(x)) { vm_throw("java/lang/NullPointerException", NULL); return; } } while (0)

/* ---------------------------------------------------------------- primitives */
static int gx_alpha = 255;   /* 255 = opaque; set by Gfx.alpha() around line/triangle drawing (DirectGraphics ARGB colours) */
static inline void putpx(px_t *d, px_t c) { *d = gx_alpha >= 255 ? c : blend565(*d, c, (unsigned)gx_alpha); }
static void g_alpha(slot_t *a) { gx_alpha = a[0] < 0 ? 0 : a[0] > 255 ? 255 : a[0]; }
/* fillRect(short[] p, int stride, x0, y0, x1, y1, color565) - rect already clipped, x1/y1 exclusive */
static void g_fillRect(slot_t *a) {
    NPE(a[0]);
    px_t *p = ARR16(a[0]); int stride = a[1], x0 = a[2], y0 = a[3], x1 = a[4], y1 = a[5]; px_t c = (px_t)a[6];
    uint32_t c2 = c | (uint32_t)c << 16;
    if (gx_alpha < 255) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) putpx(&p[y * stride + x], c); return; }
    for (int y = y0; y < y1; y++) {
        px_t *r = p + y * stride + x0; int n = x1 - x0;
        if (((uintptr_t)r & 2) && n) { *r++ = c; n--; }
        uint32_t *r4 = (uint32_t *)r;
        for (int k = n >> 1; k > 0; k--) *r4++ = c2;
        if (n & 1) *(px_t *)r4 = c;
    }
}
/* line(p, stride, cx0,cy0,cx1,cy1 (exclusive), x0,y0,x1,y1, color, dotted) */
static void g_line(slot_t *a) {
    NPE(a[0]);
    px_t *p = ARR16(a[0]); int stride = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    int x0 = a[6], y0 = a[7], x1 = a[8], y1 = a[9]; px_t c = (px_t)a[10]; int dotted = a[11];
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy, n = 0;
    if (dx > 100000 || -dy > 100000) return;
    for (;;) {
        if (x0 >= cx0 && x0 < cx1 && y0 >= cy0 && y0 < cy1 && (!dotted || !(n & 2))) putpx(&p[y0 * stride + x0], c);
        n++;
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static void hspan(px_t *p, int stride, int cx0, int cy0, int cx1, int cy1, int y, int xl, int xr, px_t c) {
    if (y < cy0 || y >= cy1) return;
    if (xl < cx0) xl = cx0;
    if (xr >= cx1) xr = cx1 - 1;
    for (px_t *r = p + y * stride + xl, *e = p + y * stride + xr; r <= e; r++) putpx(r, c);
}
static void fill_tri(px_t *p, int stride, int cx0, int cy0, int cx1, int cy1, int x0, int y0, int x1, int y1, int x2, int y2, px_t c) {
    int ymin = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2), ymax = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    int xs[3] = { x0, x1, x2 }, ys[3] = { y0, y1, y2 };
    if (ymin < cy0) ymin = cy0;
    if (ymax >= cy1) ymax = cy1 - 1;
    for (int y = ymin; y <= ymax; y++) {
        int xl = 0x7fffffff, xr = -0x7fffffff;
        for (int i = 0; i < 3; i++) {
            int j = (i + 1) % 3, ya = ys[i], yb = ys[j], xa = xs[i], xb = xs[j];
            if (ya == yb) { if (y == ya) { if (xa < xl) xl = xa; if (xb < xl) xl = xb; if (xa > xr) xr = xa; if (xb > xr) xr = xb; } continue; }
            if ((y < ya && y < yb) || (y > ya && y > yb)) continue;
            /* always from the upper vertex, rounded to nearest (floor of x+0.5): triangles sharing an edge agree exactly */
            if (ya > yb) { int t = xa; xa = xb; xb = t; t = ya; ya = yb; yb = t; }
            int64_t nn = (int64_t)(xb - xa) * (y - ya) * 2 + (yb - ya), dd = (int64_t)(yb - ya) * 2, fq = nn / dd;
            if (nn % dd < 0) fq--;
            int x = xa + (int)fq;
            if (x < xl) xl = x;
            if (x > xr) xr = x;
        }
        if (xl <= xr) hspan(p, stride, cx0, cy0, cx1, cy1, y, xl, xr, c);
    }
}
static void g_tri(slot_t *a) {
    NPE(a[0]);
    fill_tri(ARR16(a[0]), a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], (px_t)a[12]);
}

/* Triangle with a strict area rule (pixel centres, top-left rule): neighbouring triangles of a polygon tile exactly,
   thin/degenerate triangles draw nothing, and alpha blending never hits a pixel twice. Used by DirectGraphics. */
/* ---- debug capture (config: dump_poly = 1, press 0 in a game): the last translucent polygons/triangles drawn */
#ifndef WITH_DUMP_POLY
#define WITH_DUMP_POLY 0
#endif
int gfx_dump_poly = 0;
void m3g_cap_arm(void); void m3g_cap_stop(void); void m3g_cap_frame(void);
#if WITH_DUMP_POLY
#define DP_N 96
#define DP_V 64
static struct { int alpha, c, n, tx, ty, cx0, cy0, cx1, cy1; int16_t x[DP_V], y[DP_V]; } dp_ring[DP_N];
static int dp_head, dp_count;
static void dp_add(int n, const int32_t *xs, const int32_t *ys, int tx, int ty, int c, int cx0, int cy0, int cx1, int cy1) {
    if (!gfx_dump_poly || gx_alpha >= 255) return;
    int k = dp_head; dp_head = (dp_head + 1) % DP_N; if (dp_count < DP_N) dp_count++;
    dp_ring[k].alpha = gx_alpha; dp_ring[k].c = c; dp_ring[k].n = n; dp_ring[k].tx = tx; dp_ring[k].ty = ty;
    dp_ring[k].cx0 = cx0; dp_ring[k].cy0 = cy0; dp_ring[k].cx1 = cx1; dp_ring[k].cy1 = cy1;
    for (int i = 0; i < n && i < DP_V; i++) { dp_ring[k].x[i] = (int16_t)xs[i]; dp_ring[k].y[i] = (int16_t)ys[i]; }
}
void gfx_dump_write(const char *path) {
    FILE *f = fopen(path, "w"); if (!f) return;
    for (int i = 0; i < dp_count; i++) {
        int k = (dp_head - dp_count + i + DP_N * 2) % DP_N;
        fprintf(f, "P a=%d c=%d n=%d t=%d,%d clip=%d,%d,%d,%d:", dp_ring[k].alpha, dp_ring[k].c, dp_ring[k].n, dp_ring[k].tx, dp_ring[k].ty, dp_ring[k].cx0, dp_ring[k].cy0, dp_ring[k].cx1, dp_ring[k].cy1);
        for (int j = 0; j < dp_ring[k].n && j < DP_V; j++) fprintf(f, " %d,%d", dp_ring[k].x[j], dp_ring[k].y[j]);
        fprintf(f, "\n");
    }
    fclose(f);
}
#else
static inline void dp_add(int n, const int32_t *xs, const int32_t *ys, int tx, int ty, int c, int cx0, int cy0, int cx1, int cy1) {
    (void)n; (void)xs; (void)ys; (void)tx; (void)ty; (void)c; (void)cx0; (void)cy0; (void)cx1; (void)cy1;
}
void gfx_dump_write(const char *path) { (void)path; }
#endif

static void g_tri2(slot_t *a) {
    NPE(a[0]);
    px_t *p = ARR16(a[0]); int stride = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    int x0 = a[6], y0 = a[7], x1 = a[8], y1 = a[9], x2 = a[10], y2 = a[11]; px_t c = (px_t)a[12];
    int64_t area = ((int64_t)x1 - x0) * ((int64_t)y2 - y0) - ((int64_t)y1 - y0) * ((int64_t)x2 - x0);
    { int32_t tx3[3] = { x0, x1, x2 }, ty3[3] = { y0, y1, y2 }; dp_add(3, tx3, ty3, 0, 0, (int)c, cx0, cy0, cx1, cy1); }
    if (!area) return;
    if (area < 0) { int t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }
    int minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2), maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2), maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    if (minx < cx0) minx = cx0;
    if (miny < cy0) miny = cy0;
    if (maxx > cx1) maxx = cx1;       /* pixels minx .. maxx-1 */
    if (maxy > cy1) maxy = cy1;
    int xv[3] = { x0, x1, x2 }, yv[3] = { y0, y1, y2 };
    int64_t A[3], B[3]; int tl[3];
    for (int i = 0; i < 3; i++) {
        int j = (i + 1) % 3;
        int64_t dx = (int64_t)xv[j] - xv[i], dy = (int64_t)yv[j] - yv[i];
        A[i] = -dy * 2;                   /* change of e per +1 pixel in x (doubled coordinates) */
        B[i] = dx * 2;                    /* per +1 pixel in y */
        tl[i] = dy < 0 || (dy == 0 && dx > 0);
    }
    for (int y = miny; y < maxy; y++) {
        int64_t e[3];
        for (int i = 0; i < 3; i++) {
            int j = (i + 1) % 3;
            e[i] = ((int64_t)xv[j] - xv[i]) * 2 * (2 * (int64_t)y + 1 - 2 * (int64_t)yv[i])
                 - ((int64_t)yv[j] - yv[i]) * 2 * (2 * (int64_t)minx + 1 - 2 * (int64_t)xv[i]);
        }
        px_t *r = p + y * stride + minx;
        for (int x = minx; x < maxx; x++, r++) {
            if ((e[0] > 0 || (e[0] == 0 && tl[0])) && (e[1] > 0 || (e[1] == 0 && tl[1])) && (e[2] > 0 || (e[2] == 0 && tl[2]))) putpx(r, c);
            e[0] += A[0] * 2; e[1] += A[1] * 2; e[2] += A[2] * 2;
        }
    }
}

/* General polygon (concave allowed), even-odd rule, pixel-centre sampling. xs/ys int[] + offsets, tx/ty translation. */
static void g_poly(slot_t *a) {
    NPE(a[0]); NPE(a[6]); NPE(a[8]);
    px_t *p = ARR16(a[0]); int stride = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    int32_t *xs = ARR32(a[6]) + a[7], *ys = ARR32(a[8]) + a[9]; int n = a[10], tx = a[11], ty = a[12]; px_t c = (px_t)a[13];
    if (n < 3 || n > 256) return;
    if (a[7] < 0 || a[9] < 0 || n > ALEN(a[6]) - a[7] || n > ALEN(a[8]) - a[9]) { vm_throw("java/lang/ArrayIndexOutOfBoundsException", NULL); return; }
    dp_add(n, xs, ys, tx, ty, (int)c, cx0, cy0, cx1, cy1);
    int miny = 0x7fffffff, maxy = -0x7fffffff;
    for (int i = 0; i < n; i++) { int y = ys[i] + ty; if (y < miny) miny = y; if (y > maxy) maxy = y; }
    if (miny < cy0) miny = cy0;
    if (maxy > cy1) maxy = cy1;                 /* rows miny .. maxy-1 */
    for (int y = miny; y < maxy; y++) {
        int64_t cr[256]; int nc = 0;
        for (int i = 0; i < n; i++) {
            int j = i + 1 == n ? 0 : i + 1;
            int64_t xa = xs[i] + tx, ya = ys[i] + ty, xb = xs[j] + tx, yb = ys[j] + ty;
            if (ya == yb) continue;
            int64_t lo = ya < yb ? ya : yb, hi = ya < yb ? yb : ya;
            if (!(2 * y + 1 >= 2 * lo && 2 * y + 1 < 2 * hi)) continue;     /* centre y+0.5 in [lo, hi) */
            /* exact pixel boundary: first pixel whose centre is right of the edge crossing. The edge is always
               evaluated from its upper vertex so two polygons sharing an edge agree to the pixel (no seams). */
            if (ya > yb) { int64_t t = xa; xa = xb; xb = t; t = ya; ya = yb; yb = t; }
            int64_t D = 2 * (yb - ya), N = 2 * xa * (yb - ya) + (2 * y + 1 - 2 * ya) * (xb - xa);
            int64_t num = 2 * N - D, den = 2 * D, q = num / den;          /* ceil((N/D) - 1/2) */
            if (num % den > 0) q++;
            int k = nc++;
            while (k > 0 && cr[k - 1] > q) { cr[k] = cr[k - 1]; k--; }
            cr[k] = q;
        }
        for (int i = 0; i + 1 < nc; i += 2) {
            int64_t xl = cr[i], xr = cr[i + 1];   /* inclusive right edge (Nokia style) */
            if (xl < cx0) xl = cx0;
            if (xr >= cx1) xr = cx1 - 1;
            for (px_t *q = p + y * stride + xl, *e = p + y * stride + xr; q <= e; q++) putpx(q, c);
        }
    }
}

static int16_t sintab[361]; static int sintab_ok;
static void init_sin(void) {
    if (sintab_ok) return;
    for (int i = 0; i <= 360; i++) sintab[i] = (int16_t)(sin(i * 3.14159265358979 / 180.0) * 16384.0 + (sin(i * 3.14159265358979 / 180.0) < 0 ? -0.5 : 0.5));
    sintab_ok = 1;
}
static int isin(int d) { d %= 360; if (d < 0) d += 360; return sintab[d]; }
static int icos(int d) { return isin(d + 90); }
/* arc(p,stride,cx0,cy0,cx1,cy1, x,y,w,h, start, arc, color, fill) */
static void g_arc(slot_t *a) {
    NPE(a[0]);
    px_t *p = ARR16(a[0]); int stride = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    int x = a[6], y = a[7], w = a[8], h = a[9], st = a[10], ar = a[11]; px_t c = (px_t)a[12]; int fill = a[13];
    if (w < 0 || h < 0) return;
    init_sin();
    if (ar > 360) ar = 360;
    if (ar < -360) ar = -360;
    int step = (w + h) < 48 ? 10 : (w + h) < 160 ? 5 : 3;
    int sgn = ar < 0 ? -1 : 1, total = ar < 0 ? -ar : ar;
    int ccx = (x * 2 + w) , ccy = (y * 2 + h);   /* centre*2 */
    int px_ = 0, py_ = 0, have = 0, fx = 0, fy = 0, d = 0;
    for (;;) {
        int deg = st + sgn * d;
        int ex = (ccx * 16384 + w * icos(deg)) / 32768 + ((ccx * 16384 + w * icos(deg)) < 0 ? 0 : 0);
        int ey = (ccy * 16384 - h * isin(deg)) / 32768;
        if (have) {
            if (fill) fill_tri(p, stride, cx0, cy0, cx1, cy1, ccx / 2, ccy / 2, px_, py_, ex, ey, c);
            else { slot_t l[12] = { a[0], stride, cx0, cy0, cx1, cy1, px_, py_, ex, ey, c, 0 }; g_line(l); }
        } else { fx = ex; fy = ey; }
        px_ = ex; py_ = ey; have = 1;
        if (d >= total) break;
        d += step; if (d > total) d = total;
    }
    (void)fx; (void)fy;
}

/* ---------------------------------------------------------------- blit */
/* blit(dst, dstride, cx0,cy0,cx1,cy1, src, sstride, alpha, sx,sy,sw,sh, dx,dy, transform) */
static void g_blit(slot_t *a) {
    NPE(a[0]); NPE(a[6]);
    px_t *dst = ARR16(a[0]); int dstr = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    px_t *src = ARR16(a[6]); int sstr = a[7]; uint8_t *al = a[8] ? ARR8(a[8]) : NULL;
    int sx = a[9], sy = a[10], sw = a[11], sh = a[12], dx = a[13], dy = a[14], tr = a[15];
    int slen = ALEN(a[6]), allen = a[8] ? ALEN(a[8]) : 0, dlen = ALEN(a[0]);
    if (sw <= 0 || sh <= 0 || sstr <= 0 || dstr <= 0 || sx < 0 || sy < 0) return;
    if ((int64_t)sy + sh - 1 < 0 || (int64_t)sx + sw - 1 < 0) return;
    int64_t max_src = (int64_t)(sy + sh - 1) * sstr + (int64_t)sx + sw;
    if (max_src > slen || (al && max_src > allen)) { vm_throw("java/lang/ArrayIndexOutOfBoundsException", NULL); return; }
    int swap = tr == 4 || tr == 5 || tr == 6 || tr == 7;
    int tw = swap ? sh : sw, th = swap ? sw : sh;
    int64_t i0 = 0, j0 = 0, i1 = tw, j1 = th;
    if (dx < cx0) i0 = (int64_t)cx0 - dx;
    if (dy < cy0) j0 = (int64_t)cy0 - dy;
    if ((int64_t)dx + i1 > cx1) i1 = (int64_t)cx1 - dx;
    if ((int64_t)dy + j1 > cy1) j1 = (int64_t)cy1 - dy;
    if (i0 >= i1 || j0 >= j1) return;
    if ((int64_t)(dy + j0) * dstr + dx + i0 < 0 || (int64_t)(dy + j1 - 1) * dstr + dx + i1 > dlen) return;
    for (int j = (int)j0; j < (int)j1; j++) {
        px_t *d = dst + (dy + j) * dstr + dx;
        if (tr == 0) {
            const px_t *s = src + (sy + j) * sstr + sx; const uint8_t *m = al ? al + (sy + j) * sstr + sx : NULL;
            if (!m) { memcpy(d + i0, s + i0, (size_t)(i1 - i0) * 2); continue; }
            for (int i = (int)i0; i < (int)i1; i++) { unsigned q = m[i]; if (q == 255) d[i] = s[i]; else if (q) d[i] = blend565(d[i], s[i], q); }
            continue;
        }
        for (int i = (int)i0; i < (int)i1; i++) {
            int x, y;
            switch (tr) {
            case 1: x = i; y = sh - 1 - j; break;
            case 2: x = sw - 1 - i; y = j; break;
            case 3: x = sw - 1 - i; y = sh - 1 - j; break;
            case 4: x = j; y = i; break;
            case 5: x = j; y = sh - 1 - i; break;
            case 6: x = sw - 1 - j; y = i; break;
            default: x = sw - 1 - j; y = sh - 1 - i; break;
            }
            int o = (sy + y) * sstr + sx + x;
            if (!al) d[i] = src[o];
            else { unsigned q = al[o]; if (q == 255) d[i] = src[o]; else if (q) d[i] = blend565(d[i], src[o], q); }
        }
    }
}
/* drawRGB(dst,dstride,clip4, int[] rgb, off, scan, x,y,w,h, processAlpha) */
static void g_drawRGB(slot_t *a) {
    NPE(a[0]); NPE(a[6]);
    px_t *dst = ARR16(a[0]); int dstr = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    int32_t *rgb = ARR32(a[6]); int off = a[7], scan = a[8], x = a[9], y = a[10], w = a[11], h = a[12], pa = a[13];
    int n = ALEN(a[6]), dlen = ALEN(a[0]);
    if (dstr <= 0) return;
    for (int j = 0; j < h; j++) {
        int yy = y + j; if (yy < cy0 || yy >= cy1) continue;
        for (int i = 0; i < w; i++) {
            int xx = x + i; if (xx < cx0 || xx >= cx1) continue;
            int64_t o = (int64_t)off + (int64_t)j * scan + i;
            if (o < 0 || o >= n) { vm_throw("java/lang/ArrayIndexOutOfBoundsException", NULL); return; }
            int64_t doff = (int64_t)yy * dstr + xx;
            if (doff < 0 || doff >= dlen) continue;
            uint32_t v = (uint32_t)rgb[o]; px_t *d = &dst[doff];
            if (!pa) *d = rgb565(v);
            else { unsigned q = v >> 24; if (q == 255) *d = rgb565(v); else if (q) *d = blend565(*d, rgb565(v), q); }
        }
    }
}
/* getRGB(pix, alpha, stride, int[] out, off, scan, x,y,w,h) */
static void g_getRGB(slot_t *a) {
    NPE(a[0]); NPE(a[3]);
    px_t *p = ARR16(a[0]); uint8_t *al = a[1] ? ARR8(a[1]) : NULL; int stride = a[2];
    int32_t *out = ARR32(a[3]); int off = a[4], scan = a[5], x = a[6], y = a[7], w = a[8], h = a[9], n = ALEN(a[3]);
    int plen = ALEN(a[0]), alen = a[1] ? ALEN(a[1]) : 0;
    if (w <= 0 || h <= 0) return;
    if (x < 0 || y < 0 || stride <= 0 || off < 0) { vm_throw("java/lang/IllegalArgumentException", NULL); return; }
    int64_t max_s = ((int64_t)y + h - 1) * stride + (int64_t)x + w;
    if (max_s > plen || (al && max_s > alen)) { vm_throw("java/lang/ArrayIndexOutOfBoundsException", NULL); return; }
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        int64_t o = (int64_t)off + (int64_t)j * scan + i;
        if (o < 0 || o >= n) continue;
        int64_t s = ((int64_t)y + j) * stride + (int64_t)x + i;
        out[o] = (int32_t)(((al ? (uint32_t)al[s] : 255u) << 24) | rgb888(p[s]));
    }
}

/* ---------------------------------------------------------------- text */
static const FontData *fd(int idx) { return &fp_fonts[(idx >= 0 && idx < 6) ? idx : 1]; }
static inline const Glyph *glyph(const FontData *f, unsigned ch) { if (ch < 32 || ch > 255) ch = '?'; return &f->g[ch - 32]; }
static uint16_t *str_chars(ref_t s, int *n) { *n = (int)OW(s)[vm.fld_str_count]; return (uint16_t *)(OW(OW(s)[vm.fld_str_value]) + 2); }

/* text(dst,stride,cx0,cy0,cx1,cy1, font, String s, off, len, x, y(top), color) */
static void g_text(slot_t *a) {
    NPE(a[0]); NPE(a[7]);
    px_t *dst = ARR16(a[0]); int dstr = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    const FontData *f = fd(a[6]); int n; uint16_t *ch = str_chars(a[7], &n);
    int off = a[8], len = a[9], x = a[10], y = a[11]; px_t c = (px_t)a[12];
    if (off < 0 || len < 0 || len > n - off) { vm_throw("java/lang/StringIndexOutOfBoundsException", NULL); return; }
    for (int i = 0; i < len; i++) {
        const Glyph *g = glyph(f, ch[off + i]);
        if (g->w) {
            int gx = x + g->xo, gy = y + g->yo, bs = (g->w + 7) >> 3; const uint8_t *b = f->bits + g->off;
            for (int r = 0; r < g->h; r++) {
                int yy = gy + r; if (yy < cy0 || yy >= cy1) continue;
                for (int k = 0; k < g->w; k++) {
                    int xx = gx + k; if (xx < cx0 || xx >= cx1) continue;
                    if (b[r * bs + (k >> 3)] & (0x80 >> (k & 7))) dst[yy * dstr + xx] = c;
                }
            }
        }
        x += g->adv;
    }
}
static void g_stringWidth(slot_t *a) {
    NPE(a[1]);
    const FontData *f = fd(a[0]); int n; uint16_t *ch = str_chars(a[1], &n); int off = a[2], len = a[3], w = 0;
    if (off < 0 || len < 0 || len > n - off) { vm_throw("java/lang/StringIndexOutOfBoundsException", NULL); return; }
    for (int i = 0; i < len; i++) w += glyph(f, ch[off + i])->adv;
    a[0] = w;
}
static void g_charWidth(slot_t *a) { a[0] = glyph(fd(a[0]), (unsigned)a[1])->adv; }
static void g_fontInfo(slot_t *a) { const FontData *f = fd(a[0]); a[0] = a[1] == 0 ? f->height : f->ascent; }

/* ---------------------------------------------------------------- PNG */
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
typedef struct { uint32_t w, h; int depth, ctype, interlace, alpha; uint8_t pal[256][3], trns[256]; int ntrns, npal; int key, kr, kg, kb; int haskey; int nidat; uint32_t idatsum; } Png;
static int png_parse(Png *P, const uint8_t *d, uint32_t n) {
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
    if (n < 33 || memcmp(d, sig, 8)) return 0;
    memset(P, 0, sizeof *P);
    uint32_t p = 8;
    int got_ihdr = 0;
    while (n - p >= 12) {
        uint32_t len = be32(d + p); const uint8_t *t = d + p + 4, *c = d + p + 8;
        if (len > n - p - 12) return 0;
        if (!memcmp(t, "IHDR", 4) && len >= 13) {
            if (c[10] != 0 || c[11] != 0) return 0;
            P->w = be32(c); P->h = be32(c + 4); P->depth = c[8]; P->ctype = c[9]; P->interlace = c[12];
            got_ihdr = 1;
        }
        else if (!memcmp(t, "PLTE", 4)) { P->npal = len / 3 > 256 ? 256 : len / 3; for (int i = 0; i < P->npal; i++) { P->pal[i][0] = c[i * 3]; P->pal[i][1] = c[i * 3 + 1]; P->pal[i][2] = c[i * 3 + 2]; } }
        else if (!memcmp(t, "tRNS", 4)) {
            if (!got_ihdr) return 0;
            if (P->ctype == 3) { P->ntrns = len > 256 ? 256 : len; memcpy(P->trns, c, P->ntrns); for (int i = 0; i < P->ntrns; i++) if (P->trns[i] != 255) P->alpha = 1; }
            else if (P->ctype == 0 && len >= 2) { P->key = c[0] << 8 | c[1]; P->haskey = 1; P->alpha = 1; }
            else if (P->ctype == 2 && len >= 6) { P->kr = c[0] << 8 | c[1]; P->kg = c[2] << 8 | c[3]; P->kb = c[4] << 8 | c[5]; P->haskey = 1; P->alpha = 1; }
        }
        else if (!memcmp(t, "IDAT", 4)) {
            if (P->idatsum > 0xffffffffu - len) return 0;
            P->nidat++; P->idatsum += len;
        }   /* any number of chunks: they are concatenated again at decode time */
        else if (!memcmp(t, "IEND", 4)) break;
        p += 12 + len;
    }
    if (!got_ihdr) return 0;
    {
        int d_ = P->depth, ct = P->ctype, ok_fmt = 0;
        if (ct == 0) ok_fmt = (d_ == 1 || d_ == 2 || d_ == 4 || d_ == 8 || d_ == 16);
        else if (ct == 2 || ct == 4 || ct == 6) ok_fmt = (d_ == 8 || d_ == 16);
        else if (ct == 3) ok_fmt = (d_ == 1 || d_ == 2 || d_ == 4 || d_ == 8);
        if (!ok_fmt) return 0;
    }
    if (P->ctype == 4 || P->ctype == 6) P->alpha = 1;
    return P->w && P->h && P->w <= 4096 && P->h <= 4096 && P->interlace <= 1 && P->nidat;
}
int jpeg_info(const uint8_t *d, int len, int *w, int *h);
int jpeg_decode(const uint8_t *d, int len, uint16_t *pix, int w, int h);
static int is_jpeg(slot_t *a) { int off = a[1], len = a[2]; return off >= 0 && len >= 4 && len <= ALEN(a[0]) - off && ARR8(a[0])[off] == 0xff && ARR8(a[0])[off + 1] == 0xd8; }
static int png_zlib_check(const uint8_t *z, uint32_t zp) {
    if (zp < 6) return 0;
    if ((z[0] & 0x0fu) != 8u || (z[0] >> 4) > 7u) return 0;
    if (((((unsigned)z[0] << 8) | z[1]) % 31u) != 0) return 0;
    if (z[1] & 0x20u) return 0; /* FDICT not allowed in PNG */
    return 1;
}
static void g_pngInfo(slot_t *a) {
    NPE(a[0]); NPE(a[3]);
    if (ALEN(a[3]) < 3) { vm_throw("java/lang/ArrayIndexOutOfBoundsException", NULL); return; }
    if (is_jpeg(a)) { int w, h; int ok = jpeg_info(ARR8(a[0]) + a[1], a[2], &w, &h); if (ok) { int32_t *o = ARR32(a[3]); o[0] = w; o[1] = h; o[2] = 0; } a[0] = ok; return; }
    int off = a[1], len = a[2];
    if (!plat_can_alloc(sizeof(Png) + 256)) { a[0] = 0; return; }
    Png *P = malloc(sizeof(Png));
    if (!P) { a[0] = 0; return; }
    int ok = off >= 0 && len >= 0 && len <= ALEN(a[0]) - off && png_parse(P, ARR8(a[0]) + off, (uint32_t)len);
    if (ok) { int32_t *o = ARR32(a[3]); o[0] = (int32_t)P->w; o[1] = (int32_t)P->h; o[2] = P->alpha; }
    free(P);
    a[0] = ok;
}
static void g_pngDecode(slot_t *a) {
    NPE(a[0]); NPE(a[3]);
    if (is_jpeg(a)) {
        int w, h, ok = jpeg_info(ARR8(a[0]) + a[1], a[2], &w, &h);
        a[0] = ok && ALEN(a[3]) >= w * h && jpeg_decode(ARR8(a[0]) + a[1], a[2], (uint16_t *)ARR16(a[3]), w, h);
        return;
    }
    int off = a[1], len = a[2];
    if (!plat_can_alloc(sizeof(Png) + 256)) { a[0] = 0; return; }
    Png *P = malloc(sizeof(Png)); uint8_t *raw = NULL, *z = NULL; int ok = 0; ref_t rref = 0;
    if (!P) { a[0] = 0; return; }
    if (off < 0 || len < 0 || len > ALEN(a[0]) - off || !png_parse(P, ARR8(a[0]) + off, (uint32_t)len)) goto done;
    {
        int ch = P->ctype == 0 ? 1 : P->ctype == 2 ? 3 : P->ctype == 3 ? 1 : P->ctype == 4 ? 2 : 4;
        uint32_t w = P->w, h = P->h, bits = ch * P->depth, bpp = bits >= 8 ? bits / 8 : 1;
        if (ALEN(a[3]) < (int)(w * h) || (a[4] && P->alpha && ALEN(a[4]) < (int)(w * h))) goto done;
        static const uint8_t ax[7] = { 0, 4, 0, 2, 0, 1, 0 }, ay[7] = { 0, 0, 4, 0, 2, 0, 1 }, sx[7] = { 8, 8, 4, 4, 2, 2, 1 }, sy[7] = { 8, 8, 8, 4, 4, 2, 2 };
        int npass = P->interlace ? 7 : 1;
        uint32_t rawlen = 0;
        for (int ps = 0; ps < npass; ps++) {
            uint32_t pw = npass == 1 ? w : (w + sx[ps] - 1 - ax[ps]) / sx[ps], ph = npass == 1 ? h : (h + sy[ps] - 1 - ay[ps]) / sy[ps];
            if (npass > 1 && (w <= ax[ps] || h <= ay[ps])) continue;
            rawlen += ((pw * bits + 7) / 8 + 1) * ph;
        }
        if (P->idatsum == 0 || !plat_can_alloc(P->idatsum + 256)) goto done;
        z = malloc(P->idatsum);
        if (plat_can_alloc(rawlen + 4096)) raw = malloc(rawlen);
        else {   /* big image and little C memory left: use the Java heap for the temporary buffer */
            rref = heap_alloc(class_array_by_name("[B"), (int)rawlen);
            if (rref) { root_push(&rref); raw = ARR8(rref); }
        }
        if (!z || !raw) goto done;
        uint32_t zp = 0;
        {   /* walk the chunks again and join the IDAT data (png_parse already checked the chunk lengths) */
            const uint8_t *d = ARR8(a[0]) + off; uint32_t q = 8, nn = (uint32_t)len;
            while (q + 12 <= nn) {
                uint32_t cl = be32(d + q);
                if (!memcmp(d + q + 4, "IDAT", 4)) { memcpy(z + zp, d + q + 8, cl); zp += cl; }
                else if (!memcmp(d + q + 4, "IEND", 4)) break;
                q += 12 + cl;
            }
        }
        if (!png_zlib_check(z, zp) || res_inflate(z + 2, zp - 6, raw, rawlen)) goto done;
        px_t *pix = ARR16(a[3]); uint8_t *al = (a[4] && P->alpha) ? ARR8(a[4]) : NULL;
        uint8_t *rp = raw;
        for (int ps = 0; ps < npass; ps++) {
            uint32_t pw = w, ph = h, x0 = 0, y0 = 0, dx = 1, dy = 1;
            if (npass > 1) {
                if (w <= ax[ps] || h <= ay[ps]) continue;
                x0 = ax[ps]; y0 = ay[ps]; dx = sx[ps]; dy = sy[ps];
                pw = (w + dx - 1 - x0) / dx; ph = (h + dy - 1 - y0) / dy;
            }
            uint32_t pstride = (pw * bits + 7) / 8;
            for (uint32_t y = 0; y < ph; y++) {
                uint8_t *row = rp + y * (pstride + 1) + 1, *prev = y ? row - (pstride + 1) : NULL; int ft = row[-1];
                for (uint32_t i = 0; i < pstride; i++) {
                    int x = i >= bpp ? row[i - bpp] : 0, b = prev ? prev[i] : 0, c = (prev && i >= bpp) ? prev[i - bpp] : 0, v = row[i];
                    switch (ft) {
                    case 1: v += x; break;
                    case 2: v += b; break;
                    case 3: v += (x + b) >> 1; break;
                    case 4: { int pp = x + b - c, pa = pp > x ? pp - x : x - pp, pb = pp > b ? pp - b : b - pp, pc = pp > c ? pp - c : c - pp;
                              v += (pa <= pb && pa <= pc) ? x : (pb <= pc ? b : c); break; }
                    }
                    row[i] = (uint8_t)v;
                }
                for (uint32_t x = 0; x < pw; x++) {
                    unsigned r, g, bl, aa = 255;
                    if (P->ctype == 3 || P->ctype == 0) {
                        unsigned v; int dep = P->depth;
                        if (dep == 8) v = row[x]; else if (dep == 16) v = row[x * 2];
                        else { unsigned per = 8 / dep; v = (row[x / per] >> (8 - dep - (x % per) * dep)) & ((1u << dep) - 1); }
                        if (P->ctype == 3) { r = P->pal[v][0]; g = P->pal[v][1]; bl = P->pal[v][2]; if ((int)v < P->ntrns) aa = P->trns[v]; }
                        else {
                            unsigned full = dep == 16 ? (unsigned)(row[x * 2] << 8 | row[x * 2 + 1]) : v;
                            if (dep < 8) v = v * 255 / ((1u << dep) - 1);
                            r = g = bl = v;
                            if (P->haskey && (int)full == P->key) aa = 0;
                        }
                    } else {
                        unsigned step = P->depth / 8; const uint8_t *q = row + x * ch * step;
                        if (P->ctype == 4) { r = g = bl = q[0]; aa = q[step]; }
                        else { r = q[0]; g = q[step]; bl = q[2 * step]; if (P->ctype == 6) aa = q[3 * step];
                               else if (P->haskey) {
                                   unsigned fr = step == 2 ? (q[0] << 8 | q[1]) : q[0], fg = step == 2 ? (q[2] << 8 | q[3]) : q[step], fb_ = step == 2 ? (q[4] << 8 | q[5]) : q[2 * step];
                                   if ((int)fr == P->kr && (int)fg == P->kg && (int)fb_ == P->kb) aa = 0; } }
                    }
                    uint32_t o = (y0 + y * dy) * w + x0 + x * dx;
                    pix[o] = rgb565(r << 16 | g << 8 | bl);
                    if (al) al[o] = (uint8_t)aa;
                }
            }
            rp += (pstride + 1) * ph;
        }
        ok = 1;
    }
done:
    free(z); if (rref) root_pop(1); else free(raw); free(P);
    a[0] = ok;
}

void plat_exit(int code);
__attribute__((weak)) uint32_t plat_largest_free_kb(void) { return 0; }
__attribute__((weak)) int plat_mkdir(const char *path) { (void)path; return -1; }
__attribute__((weak)) int plat_decline_pressed(void) { return 0; }
static uint16_t *diag_clean_strip;
static int diag_strip_w, diag_strip_h;
static int diag_fps, diag_fps_cnt;
static uint64_t diag_fps_t0;
static int diag_pb_armed, diag_key_exit_armed;
static uint64_t diag_pb_hold_t0, diag_key_exit_t0;
#define DIAG_EXIT_HOLD_MS 5000u
static char diag_shot_msg[12];
static uint64_t diag_shot_msg_until;
static int diag_shot_ok;
static int diag_shot_next_idx;
#define DIAG_OVERLAY_H 33
static void diag_free_strip(void) {
    if (diag_clean_strip) { free(diag_clean_strip); diag_clean_strip = NULL; }
    diag_strip_w = diag_strip_h = 0;
}
static void diag_capture_strip(const px_t *fb, int pw, int ph) {
    if (!fb || pw <= 0 || ph <= 0) return;
    int h = ph > DIAG_OVERLAY_H ? DIAG_OVERLAY_H : ph;
    int y0 = ph - h;
    if (!diag_clean_strip || diag_strip_w != pw || diag_strip_h != h) {
        diag_free_strip();
        if (!plat_can_alloc((size_t)pw * (size_t)h * 2u + 512u)) return;
        diag_clean_strip = malloc((size_t)pw * (size_t)h * 2u);
        if (!diag_clean_strip) return;
        diag_strip_w = pw;
        diag_strip_h = h;
    }
    memcpy(diag_clean_strip, fb + (size_t)y0 * (size_t)pw, (size_t)pw * (size_t)h * 2u);
}
static void diag_restore_strip(px_t *fb, int pw, int ph) {
    if (!fb || !diag_clean_strip || diag_strip_w != pw || diag_strip_h <= 0 || diag_strip_h > ph) return;
    int y0 = ph - diag_strip_h;
    memcpy(fb + (size_t)y0 * (size_t)pw, diag_clean_strip, (size_t)pw * (size_t)diag_strip_h * 2u);
}
/* Decode a PNG icon directly to a tiny sz x sz RGB565 bitmap + alpha bitmask (bit x = opaque).
 * Returns 1 on success, 0 on invalid/oversized/OOM. Never touches the Java heap. */
int gfx_png_decode_icon(const uint8_t *d, uint32_t len, uint16_t *out_rgb, uint16_t *out_mask, int sz) {
    if (!d || len < 33 || !out_rgb || !out_mask || sz <= 0 || sz > 16) return 0;
    if (!plat_can_alloc(sizeof(Png) + 256)) return 0;
    Png *P = malloc(sizeof(Png));
    uint8_t *z = NULL, *raw = NULL;
    int ok = 0;
    if (!P) return 0;
    if (!png_parse(P, d, len) || P->w > 256 || P->h > 256 || P->idatsum == 0 || P->idatsum > 65536u) goto done;
    {
        int ch = P->ctype == 0 ? 1 : P->ctype == 2 ? 3 : P->ctype == 3 ? 1 : P->ctype == 4 ? 2 : 4;
        uint32_t w = P->w, h = P->h, bits = (uint32_t)ch * (uint32_t)P->depth, bpp = bits >= 8 ? bits / 8 : 1;
        static const uint8_t ax[7] = { 0, 4, 0, 2, 0, 1, 0 }, ay[7] = { 0, 0, 4, 0, 2, 0, 1 };
        static const uint8_t sx[7] = { 8, 8, 4, 4, 2, 2, 1 }, sy[7] = { 8, 8, 8, 4, 4, 2, 2 };
        int npass = P->interlace ? 7 : 1;
        uint32_t rawlen = 0;
        for (int ps = 0; ps < npass; ps++) {
            uint32_t pw = npass == 1 ? w : (w + sx[ps] - 1 - ax[ps]) / sx[ps];
            uint32_t ph = npass == 1 ? h : (h + sy[ps] - 1 - ay[ps]) / sy[ps];
            if (npass > 1 && (w <= ax[ps] || h <= ay[ps])) continue;
            rawlen += ((pw * bits + 7) / 8 + 1) * ph;
        }
        if (rawlen == 0 || rawlen > 262144u) goto done;
        if (!plat_can_alloc(P->idatsum + rawlen + 4096u)) goto done;
        z = malloc(P->idatsum);
        raw = malloc(rawlen);
        if (!z || !raw) goto done;
        uint32_t zp = 0, q = 8;
        while (q + 12 <= len) {
            uint32_t cl = be32(d + q);
            if (!memcmp(d + q + 4, "IDAT", 4)) { memcpy(z + zp, d + q + 8, cl); zp += cl; }
            else if (!memcmp(d + q + 4, "IEND", 4)) break;
            q += 12 + cl;
        }
        if (!png_zlib_check(z, zp) || res_inflate(z + 2, zp - 6, raw, rawlen)) goto done;
        /* Keep a full decoded buffer only if interlaced or scaling; simplest: decode into temp w*h 3-byte?
         * Better: allocate w*h*2 + w*h only for tiny PNGs? Actually allocate 1 row or temp RGBA565?
         * For <=256x256, cap rawlen already limits size; decode directly into out_rgb/out_mask for non-interlaced,
         * or allocate w*h*2+w*h (or direct scatter when npass==1). */
        memset(out_rgb, 0, (size_t)sz * (size_t)sz * 2u);
        memset(out_mask, 0, (size_t)sz * 2u);
        uint32_t max_pix = w * h;
        uint16_t *tmpp = NULL; uint8_t *tmpa = NULL;
        if (npass > 1) {
            if (max_pix > 65536u || !plat_can_alloc(max_pix * 3u + 1024u)) goto done;
            tmpp = malloc(max_pix * 2u);
            tmpa = malloc(max_pix);
            if (!tmpp || !tmpa) { free(tmpp); free(tmpa); goto done; }
            memset(tmpp, 0, max_pix * 2u);
            memset(tmpa, 255, max_pix);
        }
        uint8_t *rp = raw;
        for (int ps = 0; ps < npass; ps++) {
            uint32_t pw = w, ph = h, x0 = 0, y0 = 0, dx = 1, dy = 1;
            if (npass > 1) {
                if (w <= ax[ps] || h <= ay[ps]) continue;
                x0 = ax[ps]; y0 = ay[ps]; dx = sx[ps]; dy = sy[ps];
                pw = (w + dx - 1 - x0) / dx; ph = (h + dy - 1 - y0) / dy;
            }
            uint32_t pstride = (pw * bits + 7) / 8;
            for (uint32_t y = 0; y < ph; y++) {
                uint8_t *row = rp + y * (pstride + 1) + 1;
                uint8_t *prev = y ? row - (pstride + 1) : NULL;
                int ft = row[-1];
                for (uint32_t i = 0; i < pstride; i++) {
                    int x = i >= bpp ? row[i - bpp] : 0;
                    int b = prev ? prev[i] : 0;
                    int c = (prev && i >= bpp) ? prev[i - bpp] : 0;
                    int v = row[i];
                    switch (ft) {
                    case 1: v += x; break;
                    case 2: v += b; break;
                    case 3: v += (x + b) >> 1; break;
                    case 4: {
                        int pp = x + b - c;
                        int pa = pp > x ? pp - x : x - pp;
                        int pb = pp > b ? pp - b : b - pp;
                        int pc = pp > c ? pp - c : c - pp;
                        v += (pa <= pb && pa <= pc) ? x : (pb <= pc ? b : c);
                        break;
                    }
                    }
                    row[i] = (uint8_t)v;
                }
                if (npass == 1) {
                    /* Nearest-neighbor direct sample: check if any destination row maps to y */
                    for (int dyi = 0; dyi < sz; dyi++) {
                        if ((uint32_t)(((uint64_t)dyi * h) / (uint32_t)sz) != y) continue;
                        for (int dxi = 0; dxi < sz; dxi++) {
                            uint32_t sxp = (uint32_t)(((uint64_t)dxi * w) / (uint32_t)sz);
                            if (sxp >= w) sxp = w - 1;
                            unsigned r, g, bl, aa = 255;
                            if (P->ctype == 3 || P->ctype == 0) {
                                unsigned v; int dep = P->depth;
                                if (dep == 8) v = row[sxp];
                                else if (dep == 16) v = row[sxp * 2];
                                else { unsigned per = 8 / dep; v = (row[sxp / per] >> (8 - dep - (sxp % per) * dep)) & ((1u << dep) - 1); }
                                if (P->ctype == 3) { r = P->pal[v][0]; g = P->pal[v][1]; bl = P->pal[v][2]; if ((int)v < P->ntrns) aa = P->trns[v]; }
                                else {
                                    unsigned full = dep == 16 ? (unsigned)(row[sxp * 2] << 8 | row[sxp * 2 + 1]) : v;
                                    if (dep < 8) v = v * 255 / ((1u << dep) - 1);
                                    r = g = bl = v;
                                    if (P->haskey && (int)full == P->key) aa = 0;
                                }
                            } else {
                                unsigned step = (unsigned)(P->depth / 8);
                                const uint8_t *qt = row + sxp * (uint32_t)ch * step;
                                if (P->ctype == 4) { r = g = bl = qt[0]; aa = qt[step]; }
                                else {
                                    r = qt[0]; g = qt[step]; bl = qt[2 * step];
                                    if (P->ctype == 6) aa = qt[3 * step];
                                    else if (P->haskey) {
                                        unsigned fr = step == 2 ? (unsigned)(qt[0] << 8 | qt[1]) : qt[0];
                                        unsigned fg = step == 2 ? (unsigned)(qt[2] << 8 | qt[3]) : qt[step];
                                        unsigned fb_ = step == 2 ? (unsigned)(qt[4] << 8 | qt[5]) : qt[2 * step];
                                        if ((int)fr == P->kr && (int)fg == P->kg && (int)fb_ == P->kb) aa = 0;
                                    }
                                }
                            }
                            out_rgb[dyi * sz + dxi] = rgb565(r << 16 | g << 8 | bl);
                            if (aa >= 128) out_mask[dyi] |= (uint16_t)(1u << dxi);
                        }
                    }
                } else {
                    for (uint32_t x = 0; x < pw; x++) {
                        unsigned r, g, bl, aa = 255;
                        if (P->ctype == 3 || P->ctype == 0) {
                            unsigned v; int dep = P->depth;
                            if (dep == 8) v = row[x];
                            else if (dep == 16) v = row[x * 2];
                            else { unsigned per = 8 / dep; v = (row[x / per] >> (8 - dep - (x % per) * dep)) & ((1u << dep) - 1); }
                            if (P->ctype == 3) { r = P->pal[v][0]; g = P->pal[v][1]; bl = P->pal[v][2]; if ((int)v < P->ntrns) aa = P->trns[v]; }
                            else {
                                unsigned full = dep == 16 ? (unsigned)(row[x * 2] << 8 | row[x * 2 + 1]) : v;
                                if (dep < 8) v = v * 255 / ((1u << dep) - 1);
                                r = g = bl = v;
                                if (P->haskey && (int)full == P->key) aa = 0;
                            }
                        } else {
                            unsigned step = (unsigned)(P->depth / 8);
                            const uint8_t *qt = row + x * (uint32_t)ch * step;
                            if (P->ctype == 4) { r = g = bl = qt[0]; aa = qt[step]; }
                            else {
                                r = qt[0]; g = qt[step]; bl = qt[2 * step];
                                if (P->ctype == 6) aa = qt[3 * step];
                                else if (P->haskey) {
                                    unsigned fr = step == 2 ? (unsigned)(qt[0] << 8 | qt[1]) : qt[0];
                                    unsigned fg = step == 2 ? (unsigned)(qt[2] << 8 | qt[3]) : qt[step];
                                    unsigned fb_ = step == 2 ? (unsigned)(qt[4] << 8 | qt[5]) : qt[2 * step];
                                    if ((int)fr == P->kr && (int)fg == P->kg && (int)fb_ == P->kb) aa = 0;
                                }
                            }
                        }
                        uint32_t o = (y0 + y * dy) * w + x0 + x * dx;
                        tmpp[o] = rgb565(r << 16 | g << 8 | bl);
                        tmpa[o] = (uint8_t)aa;
                    }
                }
            }
            rp += (pstride + 1) * ph;
        }
        if (tmpp) {
            for (int dyi = 0; dyi < sz; dyi++) {
                uint32_t syp = (uint32_t)(((uint64_t)dyi * h) / (uint32_t)sz);
                if (syp >= h) syp = h - 1;
                for (int dxi = 0; dxi < sz; dxi++) {
                    uint32_t sxp = (uint32_t)(((uint64_t)dxi * w) / (uint32_t)sz);
                    if (sxp >= w) sxp = w - 1;
                    uint32_t o = syp * w + sxp;
                    out_rgb[dyi * sz + dxi] = tmpp[o];
                    if (tmpa[o] >= 128) out_mask[dyi] |= (uint16_t)(1u << dxi);
                }
            }
            free(tmpp);
            free(tmpa);
        }
        ok = 1;
    }
done:
    free(z); free(raw); free(P);
    return ok;
}

/* ---------------------------------------------------------------- screen */
uint64_t gfx_last_present;
int gfx_midlet_w = 240, gfx_midlet_h = 320, gfx_scale_mode = 1, gfx_fps_log = 0;
int gfx_err_log = 0, gfx_key_log = 0;
uint64_t plat_time_ms(void);
static void g_screenW(slot_t *a) { a[0] = gfx_midlet_w; }
static void g_screenH(slot_t *a) { a[0] = gfx_midlet_h; }
int gfx_lcd_w = 240, gfx_lcd_h = 320;   /* the LCD's own size as the game sees it (after draw_direction), for the system screens */
static void g_lcdW(slot_t *a) { a[0] = gfx_lcd_w; }
static void g_lcdH(slot_t *a) { a[0] = gfx_lcd_h; }

int gfx_soft_rot = 0;   /* 0..3: picture is stored turned in the framebuffer (draw_direction), LCD/platform untouched */
static int last_geo[7];
extern unsigned pf_pres_ms, pf_pres_n, pf_idle_ms, pf_gc_ms, pf_n3_ms;
static int present_core2(px_t *src, int sw, int sh, int srclen);
static void diag_draw_overlay(px_t *fb, int pw, int ph);
static int diag_overlay_on;
static int present_core(px_t *src, int sw, int sh, int srclen) { uint64_t t = plat_time_ms(); int r = present_core2(src, sw, sh, srclen); pf_pres_ms += (unsigned)(plat_time_ms() - t); pf_pres_n++; return r; }
static uint64_t pres_t0; static int pres_n;
static unsigned pres_l_i, pres_l_g, pres_l_n;
#ifdef JZ_PROF
static int pres_snaps; static uint64_t pres_last_snap;
#endif
static int present_core2(px_t *src, int sw, int sh, int srclen) {
    int fw, fh;
    int wt = plat_ready();
    if (wt > 0) return wt;
    px_t *fb = plat_fb(&fw, &fh);
    int pw = fw, ph = fh, rot = gfx_soft_rot & 3;
    if (rot & 1) { fw = ph; fh = pw; }      /* the game sees the turned screen */
    if (!fb || fw <= 0 || fh <= 0 || sw <= 0 || sh <= 0 || (int64_t)srclen < (int64_t)sw * sh) return 0;
    int dw, dh;
    switch (gfx_scale_mode) {
    case 0: dw = sw; dh = sh; break;
    case 3: dw = fw; dh = fh; break;
    case 2: { int k = fw / sw < fh / sh ? fw / sw : fh / sh; if (k < 1) k = 1; dw = sw * k; dh = sh * k; break; }
    default:
        if ((int64_t)fw * sh <= (int64_t)fh * sw) { dw = fw; dh = (int)((int64_t)sh * fw / sw); } else { dh = fh; dw = (int)((int64_t)sw * fh / sh); }
    }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    int ox = (fw - dw) / 2, oy = (fh - dh) / 2;
    int geo[7] = { fw, fh, dw, dh, sw, sh, rot };
    if (memcmp(geo, last_geo, sizeof geo)) { memset(fb, 0, (size_t)fw * fh * 2); memcpy(last_geo, geo, sizeof geo); }
    else if (diag_overlay_on && diag_clean_strip) { diag_restore_strip(fb, pw, ph); }
    if (!rot && dw == sw && dh == sh && fw == sw && fh == sh && ox == 0 && oy == 0) {
        memcpy(fb, src, (size_t)sw * sh * 2);
        goto flip;
    }
    if (rot) {
        /* Walk the panel in its own scan order (left to right, top to bottom) and fetch the source pixel
           that belongs there, so the picture is written in the same direction the LCD refreshes. */
        static int16_t xm[1024], ym[1024];
        if (fw > 1024 || fh > 1024) return 0;
        for (int v = 0; v < fw; v++) xm[v] = (int16_t)((v >= ox && v < ox + dw) ? (int64_t)(v - ox) * sw / dw : -1);
        for (int v = 0; v < fh; v++) ym[v] = (int16_t)((v >= oy && v < oy + dh) ? (int64_t)(v - oy) * sh / dh : -1);
        for (int py = 0; py < ph; py++) {
            px_t *drow = fb + py * pw;
            if (rot == 1) { int sx = xm[py]; if (sx < 0) continue;
                for (int px = 0; px < pw; px++) { int sy = ym[fh - 1 - px]; if (sy >= 0) drow[px] = src[sy * sw + sx]; } }
            else if (rot == 3) { int sx = xm[fw - 1 - py]; if (sx < 0) continue;
                for (int px = 0; px < pw; px++) { int sy = ym[px]; if (sy >= 0) drow[px] = src[sy * sw + sx]; } }
            else { int sy = ym[fh - 1 - py]; if (sy < 0) continue; const px_t *srow = src + sy * sw;
                for (int px = 0; px < pw; px++) { int sx = xm[fw - 1 - px]; if (sx >= 0) drow[px] = srow[sx]; } }
        }
        goto flip;
    }
    static int16_t xmap[1024];
    int x0 = ox < 0 ? 0 : ox, x1 = ox + dw > fw ? fw : ox + dw, y0 = oy < 0 ? 0 : oy, y1 = oy + dh > fh ? fh : oy + dh;
    if (x1 - x0 > 1024) x1 = x0 + 1024;
    for (int x = x0; x < x1; x++) xmap[x - x0] = (int16_t)((int64_t)(x - ox) * sw / dw);
    int prev_sy = -1; px_t *prev_row = NULL;
    for (int y = y0; y < y1; y++) {
        int sy = (int)((int64_t)(y - oy) * sh / dh); px_t *drow = fb + y * fw + x0;
        if (sy == prev_sy && prev_row) { memcpy(drow, prev_row, (size_t)(x1 - x0) * 2); }
        else {
            const px_t *srow = src + sy * sw;
            if (dw == sw) memcpy(drow, srow + (x0 - ox), (size_t)(x1 - x0) * 2);
            else for (int x = 0; x < x1 - x0; x++) drow[x] = srow[xmap[x]];
        }
        prev_sy = sy; prev_row = drow;
    }
flip:
    m3g_cap_frame();
    {
        extern uint32_t diag_pres_cnt;
        extern void diag_on_present(void);
        diag_pres_cnt++;
        diag_on_present();
    }
    if (diag_overlay_on) {
        uint64_t now_f = plat_time_ms();
        if (!diag_fps_t0) diag_fps_t0 = now_f;
        diag_fps_cnt++;
        uint64_t dt = now_f - diag_fps_t0;
        if (dt >= 1000) {
            diag_fps = (int)((uint64_t)diag_fps_cnt * 1000u / dt);
            diag_fps_cnt = 0;
            diag_fps_t0 = now_f;
        }
        diag_capture_strip(fb, pw, ph);
        diag_draw_overlay(fb, pw, ph);
    }
    plat_flip();
    if (gfx_fps_log) {
        uint64_t t = plat_time_ms(); pres_n++; gfx_last_present = t;
        if (!pres_t0) pres_t0 = t;
        if (t - pres_t0 >= 5000) { printf("[fpjvm] %d frames in %d ms = %d.%d fps, heap free %u KB", pres_n, (int)(t - pres_t0), (int)(pres_n * 1000 / (t - pres_t0)), (int)(pres_n * 10000 / (t - pres_t0) % 10), (unsigned)(heap_free_bytes() >> 10));
        { unsigned ci = pf_idle_ms, cg = pf_gc_ms, cn = pf_n3_ms; printf("  | per window: idle %u ms, GC %u ms, N3.render %u ms", ci - pres_l_i, cg - pres_l_g, cn - pres_l_n); pres_l_i = ci; pres_l_g = cg; pres_l_n = cn; }
        { extern int swap_on; extern unsigned swap_stats(unsigned *, unsigned *); if (swap_on) { unsigned r, rk, e = swap_stats(&r, &rk); printf("  | swap: %u evicted, %u restored (%u KB)", e, r, rk); } }
        printf("\n"); fflush(stdout);
#ifdef JZ_PROF
        { extern void jz_report(void); if (((pres_n <= 4 && t - pres_t0 >= 12000) || (t - pres_t0 >= 4000 && pres_n * 2000 < (t - pres_t0) * 5)) && pres_snaps < 6 && t - pres_last_snap >= 15000) { pres_snaps++; pres_last_snap = t; printf("[prof] --- snapshot after a slow window (loading?) ---\n"); jz_report(); fflush(stdout); } }
#endif
        pres_t0 = t; pres_n = 0; }
    }
    return 0;
}
int gfx_present_buf(uint16_t *src, int sw, int sh) { return present_core(src, sw, sh, sw * sh); }
static void g_present(slot_t *a) {
    NPE(a[0]);
    a[0] = present_core(ARR16(a[0]), a[1], a[2], (int)ALEN(a[0]));
}

/* ---------------------------------------------------------------- keys */
/* ---- * + # diagnostic overlay (key log + missing native / exception) ---- */
static int diag_star_down, diag_pound_down, diag_pound_swallow;
static uint64_t diag_star_ms;
static char diag_keys[2][20];
static int diag_kidx;
static char diag_err[96];
static int diag_err_locked;
static int diag_log_n, diag_in_log;
static int key_log_n, key_in_log;
static uint64_t key_last_hb_ms;
static int key_snap_pend;
static uint32_t key_snap_pres;
static uint32_t diag_disp_cnt;
uint32_t diag_pres_cnt;
static int diag_has_cur = -1;
static int keyq_cnt; /* forward decl for overlay */
static int rel_pend_k, rel_pend_raw;
static uint64_t rel_pend_ms;
static uint32_t rel_active_pres;
static int rel_active_k;

void diag_key_log(const char *line) {
#ifdef FP_PHONE
    if (!gfx_key_log || !line || !line[0] || key_in_log || key_log_n >= 160) return;
    key_in_log = 1;
    FILE *f = NULL;
    if (key_log_n == 0) {
        f = fopen("/fpbin/fpjvm_key.txt", "wb");
    } else {
        f = fopen("/fpbin/fpjvm_key.txt", "r+b");
        if (f) fseek(f, 0, SEEK_END);
        else f = fopen("/fpbin/fpjvm_key.txt", "wb");
    }
    if (f) {
        fwrite(line, 1, strlen(line), f);
        fwrite("\r\n", 1, 2, f);
        fflush(f);
        fclose(f);
        key_log_n++;
    }
    key_in_log = 0;
#else
    (void)line;
#endif
}

void diag_key_log_start(const char *jar) {
    char b[160];
    key_log_n = 0;
    key_last_hb_ms = plat_time_ms();
    if (!gfx_key_log) return;
    snprintf(b, sizeof b, "START jar=%s ms=%u pres=%u", jar ? jar : "(none)",
             (unsigned)plat_time_ms(), (unsigned)diag_pres_cnt);
    diag_key_log(b);
}

#ifdef FP_PHONE
static int diag_rd_static(Class *c, const char *nm, const char *desc, uint32_t *out) {
    if (!c || c->state != ST_INITED || !c->statics) return 0;
    for (int i = 0; i < c->nfields; i++) {
        Field *f = &c->fields[i];
        if ((f->access & ACC_STATIC) && f->cls == c && !strcmp(f->name, nm) && !strcmp(f->desc, desc)) {
            *out = c->statics[f->slot];
            return 1;
        }
    }
    return 0;
}
#endif

static void diag_log_game_fields(const char *tag) {
#ifdef FP_PHONE
    if (!gfx_key_log) return;
    uint32_t a, b, cc, d, e;
    char buf[128];
    Class *cg = class_find("g");
    if (cg && diag_rd_static(cg, "H", "Z", &a) && diag_rd_static(cg, "az", "I", &b) &&
        diag_rd_static(cg, "ay", "I", &cc) && diag_rd_static(cg, "aA", "I", &d) &&
        diag_rd_static(cg, "aB", "I", &e)) {
        snprintf(buf, sizeof buf, "F %s ms=%u pres=%u g H=%u az=0x%x ay=0x%x aA=0x%x aB=0x%x",
                 tag, (unsigned)plat_time_ms(), (unsigned)diag_pres_cnt,
                 (unsigned)(a & 0xff), (unsigned)b, (unsigned)cc, (unsigned)d, (unsigned)e);
        diag_key_log(buf);
        return;
    }
    Class *cf = class_find("f");
    if (cf && diag_rd_static(cf, "dN", "Z", &a) && diag_rd_static(cf, "dm", "I", &b) &&
        diag_rd_static(cf, "dn", "I", &cc) && diag_rd_static(cf, "do", "I", &d) &&
        diag_rd_static(cf, "dl", "I", &e)) {
        snprintf(buf, sizeof buf, "F %s ms=%u pres=%u f dN=%u dm=0x%x dn=0x%x do=0x%x dl=0x%x",
                 tag, (unsigned)plat_time_ms(), (unsigned)diag_pres_cnt,
                 (unsigned)(a & 0xff), (unsigned)b, (unsigned)cc, (unsigned)d, (unsigned)e);
        diag_key_log(buf);
    }
#else
    (void)tag;
#endif
}

static void diag_log_hb(void) {
#ifdef FP_PHONE
    if (!gfx_key_log) return;
    char b[160];
    int pos = snprintf(b, sizeof b, "H ms=%u pres=%u Q=%d D=%u C=%c rel_k=%d T=",
                       (unsigned)plat_time_ms(), (unsigned)diag_pres_cnt, keyq_cnt,
                       (unsigned)diag_disp_cnt,
                       diag_has_cur < 0 ? '?' : (diag_has_cur ? '1' : '0'),
                       rel_pend_k);
    static const char stc[6] = { 'D', 'R', 'S', 'M', 'W', 'J' };
    for (int i = 0; i < MAX_THREADS && pos < (int)sizeof(b) - 5; i++) {
        JThread *t = &jthreads[i];
        if (t->state == TS_FREE) continue;
        char ch = (t->state < 6) ? stc[t->state] : '?';
        pos += snprintf(b + pos, sizeof(b) - pos, "%d%c,", t->tid, ch);
    }
    diag_key_log(b);
#endif
}

void diag_on_present(void) {
#ifdef FP_PHONE
    uint64_t now = plat_time_ms();
    if (key_snap_pend && diag_pres_cnt >= key_snap_pres + 1) {
        key_snap_pend = 0;
        diag_log_game_fields("p1");
    }
    if ((diag_pres_cnt % 20u) == 0u) {
        key_last_hb_ms = now;
        diag_log_hb();
    }
#endif
}

static void g_logKey(slot_t *a) {
#ifdef FP_PHONE
    if (!gfx_key_log) return;
    char cls[48], b[160];
    if (a[0]) str_to_utf8((ref_t)a[0], cls, sizeof cls);
    else snprintf(cls, sizeof cls, "null");
    snprintf(b, sizeof b, "J ms=%u cls=%s code=%d dn=%d fs=%d cmd=%d Q=%d D=%u P=%u",
             (unsigned)plat_time_ms(), cls, (int)a[1], (int)a[2], (int)a[3], (int)a[4],
             keyq_cnt, (unsigned)diag_disp_cnt, (unsigned)diag_pres_cnt);
    diag_key_log(b);
#else
    (void)a;
#endif
}

void diag_log_file(const char *line) {
#ifdef FP_PHONE
    if (!gfx_err_log || !line || !line[0] || diag_in_log || diag_log_n >= 48) return;
    diag_in_log = 1;
    FILE *f = NULL;
    if (diag_log_n == 0) {
        f = fopen("/fpbin/fpjvm_err.txt", "wb");
    } else {
        f = fopen("/fpbin/fpjvm_err.txt", "r+b");
        if (f) fseek(f, 0, SEEK_END);
        else f = fopen("/fpbin/fpjvm_err.txt", "wb");
    }
    if (f) {
        fwrite(line, 1, strlen(line), f);
        fwrite("\r\n", 1, 2, f);
        fflush(f);
        fclose(f);
        diag_log_n++;
    }
    diag_in_log = 0;
#else
    (void)line;
#endif
}

static int pfx_skip(const char *s, const char *p) {
    size_t n = strlen(p);
    return !strncmp(s, p, n) ? (int)n : 0;
}

void diag_fmt_compact(const char *cls, const char *msg, char *out, int cap) {
    const char *sc = cls ? strrchr(cls, '/') : NULL;
    sc = sc ? sc + 1 : (cls ? cls : "?");
    if (!strcmp(sc, "NoSuchMethodError")) sc = "NSME";
    else if (!strcmp(sc, "NoSuchFieldError")) sc = "NSFE";
    else if (!strcmp(sc, "NoClassDefFoundError")) sc = "NCDF";
    else if (!strcmp(sc, "ClassNotFoundException")) sc = "CNFE";
    else if (!strcmp(sc, "UnsatisfiedLinkError")) sc = "ULE";
    else if (!strcmp(sc, "NullPointerException")) sc = "NPE";
    else if (!strcmp(sc, "ArrayIndexOutOfBoundsException")) sc = "AIOOB";
    else if (!strcmp(sc, "NumberFormatException")) sc = "NFE";
    else if (!strcmp(sc, "IllegalArgumentException")) sc = "IAE";
    int n = snprintf(out, (size_t)cap, "%s:", sc);
    if (!msg || !msg[0] || n >= cap - 1) return;
    const char *p = msg;
    while (*p && n < cap - 1) {
        int sk = 0;
        if ((sk = pfx_skip(p, "java/lang/"))) { p += sk; continue; }
        if ((sk = pfx_skip(p, "java/util/"))) { p += sk; continue; }
        if ((sk = pfx_skip(p, "java/io/"))) { p += sk; continue; }
        if ((sk = pfx_skip(p, "javax/microedition/lcdui/"))) { p += sk; continue; }
        if ((sk = pfx_skip(p, "javax/microedition/"))) { p += sk; continue; }
        if ((sk = pfx_skip(p, "Ljava/lang/String;"))) {
            int w = snprintf(out + n, (size_t)(cap - n), "Str;"); n += (w > 0 && w < cap - n) ? w : (cap - n - 1); p += sk; continue;
        }
        if ((sk = pfx_skip(p, "Ljava/lang/Object;"))) {
            int w = snprintf(out + n, (size_t)(cap - n), "Obj;"); n += (w > 0 && w < cap - n) ? w : (cap - n - 1); p += sk; continue;
        }
        if ((sk = pfx_skip(p, "Ljava/lang/Integer;"))) {
            int w = snprintf(out + n, (size_t)(cap - n), "Int;"); n += (w > 0 && w < cap - n) ? w : (cap - n - 1); p += sk; continue;
        }
        out[n++] = *p++;
    }
    if (n >= cap) n = cap - 1;
    out[n] = 0;
}

void diag_set_err_ex(const char *s, int prio) {
    if (!s || !s[0]) return;
    if (!prio && diag_err_locked) return;
    snprintf(diag_err, sizeof diag_err, "%s", s);
    if (prio) diag_err_locked = 1;
}
void diag_set_err(const char *s) { diag_set_err_ex(s, 0); }

static void g_logErr(slot_t *a) {
    if (!a[0]) return;
    char buf[96];
    str_to_utf8((ref_t)a[0], buf, sizeof buf);
    diag_set_err_ex(buf, 1);
}

static void g_diagDispatch(slot_t *a) {
    int v = (int)a[0];
    if (v == 2) { diag_has_cur = 1; return; }
    diag_has_cur = v ? 1 : 0;
    if (v) diag_disp_cnt++;
}

static void diag_record_key(int raw, int midp, int down) {
    snprintf(diag_keys[diag_kidx & 1], sizeof diag_keys[0], "r%02x>%d%c", raw & 0xff, midp, down ? 'D' : 'U');
    diag_kidx++;
}

#ifdef FP_PHONE
/* Compact 3x5 bitmap font (octal: 5 rows x 3 bits) => 4px advance, 31 chars/row on 128px */
static uint16_t diag_glyph(int ch) {
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    switch (ch) {
    case '0': return 075557; case '1': return 026227; case '2': return 071747; case '3': return 071717;
    case '4': return 055711; case '5': return 074717; case '6': return 074757; case '7': return 071122;
    case '8': return 075757; case '9': return 075717;
    case 'A': return 025755; case 'B': return 065656; case 'C': return 074447; case 'D': return 065556;
    case 'E': return 074647; case 'F': return 074644; case 'G': return 074557; case 'H': return 055755;
    case 'I': return 072227; case 'J': return 011157; case 'K': return 055655; case 'L': return 044447;
    case 'M': return 057755; case 'N': return 057775; case 'O': return 075557; case 'P': return 075744;
    case 'Q': return 075571; case 'R': return 065655; case 'S': return 074717; case 'T': return 072222;
    case 'U': return 055557; case 'V': return 055552; case 'W': return 055775; case 'X': return 055255;
    case 'Y': return 055222; case 'Z': return 071247;
    case ':': return 002020; case '.': return 000002; case '-': return 000700; case '>': return 042124;
    case '/': return 011244; case '@': return 075747; case '_': return 000007; case '+': return 002720;
    case '(': return 024442; case ')': return 021112; case ' ': return 000000;
    default:  return 071202;
    }
}
static void diag_text_mini(px_t *fb, int pw, int ph, int x, int y, const char *s, px_t fg) {
    for (; *s && x + 3 <= pw; s++, x += 4) {
        uint16_t g = diag_glyph((unsigned char)*s);
        for (int r = 0; r < 5; r++) {
            int py = y + r;
            if (py < 0 || py >= ph) continue;
            unsigned bits = (g >> ((4 - r) * 3)) & 7;
            for (int c = 0; c < 3; c++)
                if (bits & (4 >> c)) fb[py * pw + x + c] = fg;
        }
    }
}
#endif

/* Save an RGB565 framebuffer as an uncompressed 24-bit Windows BMP (bottom-up BGR888).
 * If clean_strip is non-NULL, rows [strip_y0, strip_y0 + strip_h) are sourced from
 * clean_strip instead of fb so the diagnostic overlay is never burned into the shot. */
int diag_save_bmp_buf(const char *path, const px_t *fb, int pw, int ph,
                      const px_t *clean_strip, int strip_y0, int strip_h) {
    if (!path || !fb || pw <= 0 || ph <= 0 || pw > 1024 || ph > 1024) return 0;
    uint32_t row_bytes = (uint32_t)pw * 3u;
    uint32_t row_stride = (row_bytes + 3u) & ~3u;
    uint32_t img_size = row_stride * (uint32_t)ph;
    uint32_t file_size = 54u + img_size;
    if (!plat_can_alloc(row_stride + 256)) return 0;
    uint8_t *rowbuf = malloc(row_stride);
    if (!rowbuf) return 0;
    FILE *f = fopen(path, "wb");
    if (!f) { free(rowbuf); return 0; }
    uint8_t hdr[54];
    memset(hdr, 0, sizeof hdr);
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_size);       hdr[3] = (uint8_t)(file_size >> 8);
    hdr[4] = (uint8_t)(file_size >> 16); hdr[5] = (uint8_t)(file_size >> 24);
    hdr[10] = 54;
    hdr[14] = 40;
    hdr[18] = (uint8_t)(pw);       hdr[19] = (uint8_t)(pw >> 8);
    hdr[20] = (uint8_t)(pw >> 16); hdr[21] = (uint8_t)(pw >> 24);
    hdr[22] = (uint8_t)(ph);       hdr[23] = (uint8_t)(ph >> 8);
    hdr[24] = (uint8_t)(ph >> 16); hdr[25] = (uint8_t)(ph >> 24);
    hdr[26] = 1;
    hdr[28] = 24;
    hdr[34] = (uint8_t)(img_size);       hdr[35] = (uint8_t)(img_size >> 8);
    hdr[36] = (uint8_t)(img_size >> 16); hdr[37] = (uint8_t)(img_size >> 24);
    int ok = (fwrite(hdr, 1, 54, f) == 54);
    if (row_stride > row_bytes) memset(rowbuf + row_bytes, 0, row_stride - row_bytes);
    for (int y = ph - 1; ok && y >= 0; y--) {
        const px_t *src = (clean_strip && y >= strip_y0 && y < strip_y0 + strip_h)
            ? clean_strip + (size_t)(y - strip_y0) * (size_t)pw
            : fb + (size_t)y * (size_t)pw;
        uint8_t *d = rowbuf;
        for (int x = 0; x < pw; x++) {
            px_t p = src[x];
            unsigned r = (p >> 11) & 31u;
            unsigned g = (p >> 5) & 63u;
            unsigned b = p & 31u;
            d[0] = (uint8_t)((b << 3) | (b >> 2));
            d[1] = (uint8_t)((g << 2) | (g >> 4));
            d[2] = (uint8_t)((r << 3) | (r >> 2));
            d += 3;
        }
        if (fwrite(rowbuf, 1, row_stride, f) != row_stride) ok = 0;
    }
    if (fclose(f) != 0) ok = 0;
    free(rowbuf);
    return ok;
}

/* Shared sequential non-overwriting /fpbin/shots/shot_XXXX.bmp writer.
 * Reused by both in-game overlay and fp_menu. */
int diag_save_next_shot(const px_t *fb, int pw, int ph,
                        const px_t *clean_strip, int strip_y0, int strip_h,
                        int *idx_io) {
    if (!fb || pw <= 0 || ph <= 0) return 0;
#ifdef FP_PHONE
    const char *dir = "/fpbin/shots";
#else
    const char *dir = "shots";
#endif
    plat_mkdir(dir);
    char path[64];
    int idx = idx_io ? *idx_io : 0;
    if (idx < 0) idx = 0;
    for (int tries = 0; tries < 10000 && idx < 10000; tries++, idx++) {
        snprintf(path, sizeof path, "%s/shot_%04d.bmp", dir, idx);
        FILE *probe = fopen(path, "rb");
        if (probe) { fclose(probe); continue; }
        break;
    }
    if (idx >= 10000) return 0;
    int ok = diag_save_bmp_buf(path, fb, pw, ph, clean_strip, strip_y0, strip_h);
    if (ok && idx_io) *idx_io = idx + 1;
    return ok;
}

static void diag_take_shot(void) {
    int pw = 0, ph = 0;
    px_t *fb = plat_fb(&pw, &ph);
    int strip_y0 = ph > diag_strip_h ? ph - diag_strip_h : 0;
    const px_t *strip = (diag_clean_strip && diag_strip_w == pw && diag_strip_h > 0) ? diag_clean_strip : NULL;
    int ok = diag_save_next_shot(fb, pw, ph, strip, strip_y0, diag_strip_h, &diag_shot_next_idx);
    diag_shot_ok = ok;
    snprintf(diag_shot_msg, sizeof diag_shot_msg, "%s", ok ? "BMP OK" : "BMP ERR");
    diag_shot_msg_until = plat_time_ms() + 2000u;
}

static void diag_draw_overlay(px_t *fb, int pw, int ph) {
#ifdef FP_PHONE
    if (!diag_overlay_on || !fb) return;
    int h = ph > DIAG_OVERLAY_H ? DIAG_OVERLAY_H : ph;
    int y0 = ph - h;
    for (int y = y0; y < ph; y++) {
        px_t *row = fb + y * pw;
        px_t bg = (y == y0) ? 0x07FF : 0x0000;
        for (int x = 0; x < pw; x++) row[x] = bg;
    }
    uint64_t now = plat_time_ms();
    int show_shot = diag_shot_msg[0] && now < diag_shot_msg_until;
    char l1[40], l2[40], l3[40], l4[40], l5[40];
    snprintf(l1, sizeof l1, "K:%s %s", diag_keys[(diag_kidx + 1) & 1], diag_keys[diag_kidx & 1]);
    snprintf(l2, sizeof l2, "Q:%d D:%u P:%u C:%c", keyq_cnt, (unsigned)diag_disp_cnt, (unsigned)diag_pres_cnt, diag_has_cur < 0 ? '?' : (diag_has_cur ? '1' : '0'));
    snprintf(l3, sizeof l3, "F:%d H:%uK R:%uK", diag_fps, (unsigned)(heap_free_bytes() >> 10), (unsigned)plat_largest_free_kb());
    int tmax = show_shot ? 22 : (int)sizeof(l4) - 4;
    int pos = snprintf(l4, sizeof l4, "T:");
    static const char stc[6] = { 'D', 'R', 'S', 'M', 'W', 'J' };
    for (int i = 0; i < MAX_THREADS && pos < tmax; i++) {
        JThread *t = &jthreads[i];
        if (t->state == TS_FREE) continue;
        char ch = (t->state < 6) ? stc[t->state] : '?';
        pos += snprintf(l4 + pos, sizeof(l4) - pos, "%d%c ", t->tid, ch);
    }
    diag_text_mini(fb, pw, ph, 1, y0 + 2, l1, 0xFFE0);
    diag_text_mini(fb, pw, ph, 1, y0 + 8, l2, 0x07FF);
    diag_text_mini(fb, pw, ph, 1, y0 + 14, l3, 0x87F0);
    diag_text_mini(fb, pw, ph, 1, y0 + 20, l4, 0xFFFF);
    if (show_shot) {
        int mlen = (int)strlen(diag_shot_msg);
        int mx = pw - mlen * 4 - 1;
        if (mx < 1) mx = 1;
        diag_text_mini(fb, pw, ph, mx, y0 + 20, diag_shot_msg, diag_shot_ok ? 0x07E0 : 0xF800);
    }
    if (diag_err[0]) {
        snprintf(l5, sizeof l5, "E:%s", diag_err);
        diag_text_mini(fb, pw, ph, 1, y0 + 26, l5, 0xF800);
    } else {
        diag_text_mini(fb, pw, ph, 1, y0 + 26, "E:none", 0x07E0);
    }
#else
    (void)fb; (void)pw; (void)ph;
#endif
}

static int map_key(int raw) {
    if (raw >= 0x30 && raw <= 0x39) return raw;
    switch (raw) {
    case 0x04: return -1; case 0x05: return -2; case 0x06: return -3; case 0x07: return -4;
    case 0x0d: return -5; case 0x01: return -5; /* itel it2163: DIAL/OK sends 0x01 */
    case 0x08: return -6; case 0x09: return -7;
    case 0x2a: return 42; case 0x23: return 35;
    }
    return 0;
}
int gfx_diag_keys = 0;   /* keys 1/3/7/9 act as the diagonal pairs UP+LEFT, UP+RIGHT, DOWN+LEFT, DOWN+RIGHT */
static int key_pend[2], key_npend;
#define KEYQ_MAX 32
static struct { int raw, midp, down; } keyq[KEYQ_MAX];
static int keyq_r, keyq_w;
static int diag_in_pump;
/* Frame-safe key release deferral: games like AC3 and AC:Revelations wipe
   pressed/held bitmasks inside keyReleased(). If DOWN+UP drain before the
   game thread finishes a frame, the press vanishes. Hold UP until >=2 frames
   have been presented after DOWN (or 800 ms, or the next DOWN arrives). */
/* (rel_* globals declared earlier for diag_log_hb) */

static void diag_refresh_now(void) {
#ifdef FP_PHONE
    int pw, ph;
    px_t *fb = plat_fb(&pw, &ph);
    if (!fb || !diag_overlay_on) return;
    diag_draw_overlay(fb, pw, ph);
    plat_flip();
#endif
}

static void diag_force_exit(void) {
    diag_overlay_on = 0;
    diag_free_strip();
    diag_pb_armed = 0;
    diag_pb_hold_t0 = 0;
    diag_key_exit_armed = 0;
    diag_key_exit_t0 = 0;
    diag_in_pump = 0;
    plat_exit(0);
}

/* Unconditionally drain hardware key events into keyq[] so * + # overlay
   works even when the game stops calling repaint()/pollKey(). */
void diag_pump_keys(void) {
    int raw, down, redraw = 0;
    if (diag_in_pump) return;
    diag_in_pump = 1;
    while (plat_key_poll(&raw, &down)) {
        int k = map_key(raw);
        if (k == 42) { diag_star_down = down; if (down) diag_star_ms = plat_time_ms(); }
        if (k == 35) {
            diag_pound_down = down;
            if (!down && diag_pound_swallow) {
                diag_pound_swallow = 0;
                continue;
            }
            if (down && (diag_star_down || (diag_star_ms != 0 && (plat_time_ms() - diag_star_ms) < 600))) {
                diag_overlay_on = !diag_overlay_on;
                diag_star_ms = 0;
                diag_pound_swallow = 1;
                if (diag_overlay_on) {
                    int pw = 0, ph = 0;
                    px_t *fb = plat_fb(&pw, &ph);
                    if (fb && pw > 0 && ph > 0) diag_capture_strip(fb, pw, ph);
                    diag_fps = 0; diag_fps_cnt = 0; diag_fps_t0 = plat_time_ms();
                    diag_pb_armed = !plat_decline_pressed();
                    diag_pb_hold_t0 = 0;
                    diag_key_exit_armed = 1;
                    diag_key_exit_t0 = 0;
                    redraw = 1;
                } else {
                    int pw = 0, ph = 0;
                    px_t *fb = plat_fb(&pw, &ph);
                    if (fb && diag_clean_strip) {
                        diag_restore_strip(fb, pw, ph);
                        plat_flip();
                    }
                    diag_free_strip();
                    diag_pb_armed = 0;
                    diag_pb_hold_t0 = 0;
                    diag_key_exit_armed = 0;
                    diag_key_exit_t0 = 0;
                    redraw = 0;
                }
                continue;
            }
        }
        if (diag_overlay_on) {
            /* Swallow Decline/Red/End host keys while overlay is open (5s hold exits cleanly). */
            if (raw == 0x0f || raw == 0x1b) {
                if (down) {
                    if (diag_key_exit_armed) {
                        uint64_t now_k = plat_time_ms();
                        if (!diag_key_exit_t0) diag_key_exit_t0 = now_k;
                        else if (now_k - diag_key_exit_t0 >= DIAG_EXIT_HOLD_MS) diag_force_exit();
                    }
                } else {
                    diag_key_exit_armed = 1;
                    diag_key_exit_t0 = 0;
                }
                continue;
            }
            /* Swallow key '0' while overlay is open: save clean 24-bit BMP screenshot on down. */
            if (raw == 0x30) {
                if (down) diag_take_shot();
                redraw = 1;
                continue;
            }
            redraw = 1;
        }
        diag_record_key(raw, k, down);
        if (keyq_cnt >= KEYQ_MAX) {
            keyq_r = (keyq_r + 1) % KEYQ_MAX;
            keyq_cnt--;
        }
        keyq[keyq_w].raw = raw;
        keyq[keyq_w].midp = k;
        keyq[keyq_w].down = down;
        keyq_w = (keyq_w + 1) % KEYQ_MAX;
        keyq_cnt++;
    }
    if (diag_overlay_on) {
        uint64_t now_pb = plat_time_ms();
        int pb = plat_decline_pressed();
        if (!pb) {
            diag_pb_armed = 1;
            diag_pb_hold_t0 = 0;
        } else if (diag_pb_armed) {
            if (!diag_pb_hold_t0) diag_pb_hold_t0 = now_pb;
            else if (now_pb - diag_pb_hold_t0 >= DIAG_EXIT_HOLD_MS) {
                diag_force_exit();
                return;
            }
        }
        if (diag_key_exit_t0 && (now_pb - diag_key_exit_t0 >= DIAG_EXIT_HOLD_MS)) {
            diag_force_exit();
            return;
        }
    }
    if (redraw) diag_refresh_now();
    {
        uint64_t now_hb = plat_time_ms();
        if (now_hb - key_last_hb_ms >= 2000) {
            key_last_hb_ms = now_hb;
            diag_log_hb();
        }
    }
    diag_in_pump = 0;
}

static int emit_key(slot_t *a, int k, int down) {
    if (gfx_dump_poly && k == 0x30) { if (down) { char pth[260]; snprintf(pth, sizeof pth, "%spolydump.txt", fs_dir); gfx_dump_write(pth); m3g_cap_arm(); } else m3g_cap_stop(); }
    if (gfx_diag_keys && (k == 0x31 || k == 0x33 || k == 0x37 || k == 0x39)) {
        int v = k == 0x31 || k == 0x33 ? -1 : -2;            /* up for 1,3  down for 7,9 */
        int h = k == 0x31 || k == 0x37 ? -3 : -4;            /* left for 1,7  right for 3,9 */
        key_pend[0] = ((h + 512) << 1) | (down ? 1 : 0);
        a[0] = ((v + 512) << 1) | (down ? 1 : 0);
        key_npend = 1;
        return 1;
    }
    a[0] = ((k + 512) << 1) | (down ? 1 : 0);
    return 1;
}

static void g_pollKey(slot_t *a) {
    if (key_npend) { a[0] = key_pend[--key_npend]; return; }
    diag_pump_keys();
    uint64_t now = plat_time_ms();
    while (keyq_cnt > 0 && keyq[keyq_r].midp == 0) { keyq_r = (keyq_r + 1) % KEYQ_MAX; keyq_cnt--; }
    if (rel_pend_k) {
        /* If another DOWN is waiting (or >=2 frames rendered, or 800 ms elapsed), flush the deferred UP first. */
        int next_is_down = (keyq_cnt > 0 && keyq[keyq_r].midp != 0 && keyq[keyq_r].down);
        const char *why = next_is_down ? "newdown" :
                          (diag_pres_cnt >= rel_active_pres + 2) ? "pres" :
                          ((now - rel_pend_ms) >= 800) ? "cap" : NULL;
        if (why) {
            int pk = rel_pend_k, pr = rel_pend_raw;
            rel_pend_k = 0; rel_pend_raw = 0;
            if (rel_active_k == pk) { rel_active_k = 0; }
            { char lb[128]; snprintf(lb, sizeof lb, "K ms=%u pres=%u raw=0x%02x midp=%d dn=0 rel=%s", (unsigned)now, (unsigned)diag_pres_cnt, pr & 0xff, pk, why); diag_key_log(lb); }
            diag_log_game_fields("up");
            emit_key(a, pk, 0);
            return;
        }
    }
    while (keyq_cnt > 0) {
        int raw = keyq[keyq_r].raw;
        int k = keyq[keyq_r].midp;
        int down = keyq[keyq_r].down;
        if (!k) { keyq_r = (keyq_r + 1) % KEYQ_MAX; keyq_cnt--; continue; }
        if (!down && rel_active_k == k && diag_pres_cnt < rel_active_pres + 2) {
            /* Defer this UP so the game thread definitely samples DOWN for >=1 full frame. */
            keyq_r = (keyq_r + 1) % KEYQ_MAX; keyq_cnt--;
            rel_pend_k = k;
            rel_pend_raw = raw;
            rel_pend_ms = now;
            { char lb[128]; snprintf(lb, sizeof lb, "KDEF ms=%u pres=%u raw=0x%02x midp=%d ap=%u", (unsigned)now, (unsigned)diag_pres_cnt, raw & 0xff, k, (unsigned)rel_active_pres); diag_key_log(lb); }
            a[0] = -1;
            return;
        }
        keyq_r = (keyq_r + 1) % KEYQ_MAX;
        keyq_cnt--;
        if (down) {
            rel_active_k = k;
            rel_active_pres = diag_pres_cnt;
            key_snap_pend = 1;
            key_snap_pres = diag_pres_cnt;
            { char lb[128]; snprintf(lb, sizeof lb, "K ms=%u pres=%u raw=0x%02x midp=%d dn=1 rel=down", (unsigned)now, (unsigned)diag_pres_cnt, raw & 0xff, k); diag_key_log(lb); }
            diag_log_game_fields("dn");
        } else {
            if (rel_active_k == k) { rel_active_k = 0; }
            { char lb[128]; snprintf(lb, sizeof lb, "K ms=%u pres=%u raw=0x%02x midp=%d dn=0 rel=pass", (unsigned)now, (unsigned)diag_pres_cnt, raw & 0xff, k); diag_key_log(lb); }
            diag_log_game_fields("up");
        }
        emit_key(a, k, down);
        return;
    }
    a[0] = -1;
}


/* ---------------------------------------------------------------- saved data files */
static int fs_path(ref_t name, char *out, int cap) {
    char nm[200], lg[72];
    if (!name) return 0;
    str_to_utf8(name, nm, sizeof nm);
    if (fs_83) {
        /* FAT card: long names; but keep using a file an older version wrote under an 8.3 name */
        char sh[16], old[300]; FILE *t;
        fs_longname(nm, lg);
        snprintf(out, cap, "%s%s%s.rms", fs_dir, fs_prefix, lg);
        if ((t = fopen(out, "rb"))) { fclose(t); return 1; }
        fs_short83(nm, sh);
        snprintf(old, sizeof old, "%s%s%s.rms", fs_dir, fs_prefix, sh);
        if ((t = fopen(old, "rb"))) { fclose(t); snprintf(out, cap, "%s", old); }
    }
    else {
        fs_longname(nm, lg);
        int w = snprintf(out, (size_t)cap, "%s%s%s.rms", fs_dir, fs_prefix, lg);
        if (w <= 0 || w >= cap) return 0;
    }
    return 1;
}
static void g_fsRead(slot_t *a) {
    char path[300];
    if (!fs_path(a[0], path, sizeof path)) { a[0] = 0; return; }
    FILE *f = fopen(path, "rb");
    if (!f) { a[0] = 0; return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n <= 0) { fclose(f); a[0] = 0; return; }   /* empty file = deleted store */
    ref_t arr = heap_alloc(vm.prim_arr[T_BYTE], (int)n);
    if (!arr) { fclose(f); vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    size_t got = fread(OW(arr) + 2, 1, n, f);
    fclose(f);
    a[0] = got == (size_t)n ? arr : 0;
}
static void g_fsWrite(slot_t *a) {
    char path[300];
    if (!fs_path(a[0], path, sizeof path) || !a[1]) { a[0] = 0; return; }
    FILE *f = fopen(path, "wb");
    if (!f) { a[0] = 0; return; }
    int n = ALEN(a[1]);
    int ok = fwrite(OW(a[1]) + 2, 1, n, f) == (size_t)n;
    if (fclose(f) != 0) ok = 0;
    a[0] = ok;
}
static void g_fsDelete(slot_t *a) {
    char path[300];
    if (!fs_path(a[0], path, sizeof path)) { a[0] = 0; return; }
    FILE *f = fopen(path, "wb");   /* portable delete: truncate to empty */
    if (f) fclose(f);
    a[0] = f != NULL;
}
static void g_fsExists(slot_t *a) {
    char path[300];
    if (!fs_path(a[0], path, sizeof path)) { a[0] = 0; return; }
    FILE *f = fopen(path, "rb");
    if (!f) { a[0] = 0; return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fclose(f);
    a[0] = n > 0;
}


/* ---- optional swap file: immutable Images (decoded PNGs) are moved out of the Java heap when it runs full ---- */
int swap_on = 0; char swap_path[96] = "fpjvm.swp"; uint32_t swap_cap = 4096u * 1024;
static FILE *swf, *swr; static int sw_dirty; static uint32_t swf_end, swf_nev, swf_nrest, swf_restkb; static int swf_bad;
static int32_t sw_prev1, sw_prev2;   /* Image.clock at the start of the last two frames: pictures used since then are the working set */
/* two kinds of swappable picture: lcdui Image (immutable PNGs) and M3G Image2D (textures; a copy in the swap file is dropped when set() changes it) */
typedef struct { Class *cls; int w, h, pix, alpha, mut, swp, lru, swa, anymut; } swk;
static swk sk[2]; static int sk_ready;
typedef struct { ref_t o; int32_t lru; uint32_t sz; int k; } swcand;
static swcand sw_c[192]; static int sw_n; static int32_t sw_max;
extern uint32_t heap_evict_want;
extern void heap_each_gap(void (*fn)(ref_t, uint32_t, uint32_t, void *), void *u);
static int sk_setup(void) {
    static const char *names[2] = { "javax/microedition/lcdui/Image", "javax/microedition/m3g/Image2D" };
    for (int k = 0; k < 2; k++) {
        Field *f; swk tmp; Class *cls = class_find(names[k]);
        if (!cls) { if (k == 0) return 0; continue; }   /* no M3G classes loaded yet: nothing of that kind exists */
        memset(&tmp, 0, sizeof tmp);
#define FL(v, n, d) f = class_find_field(cls, n, d); if (!f) { memset(&sk[k], 0, sizeof sk[k]); return 0; } tmp.v = f->slot;
        FL(w, "w", "I") FL(h, "h", "I") FL(pix, "pix", "[S") FL(alpha, k ? "al" : "alpha", "[B") FL(mut, "mutable", "Z")
        FL(swp, "swp", "I") FL(lru, "lru", "I") FL(swa, "swa", "I")
#undef FL
        tmp.anymut = k;   /* Image2D: mutable ones are fine too (set() invalidates the file copy) */
        tmp.cls = cls;
        sk[k] = tmp;
    }
    return 1;
}
static int sw_kind(const uint32_t *o) {
    for (int k = 0; k < 2; k++) if (sk[k].cls && R2P(o[0]) == (void *)sk[k].cls) return k;
    return -1;
}
/* is this object a swap candidate (drawn before the threshold, pixels present, big enough)? returns its size or 0 */
static uint32_t sw_cand_ok(const uint32_t *o, int k, int32_t thr) {
    const swk *c = &sk[k];
    if (!o[c->pix] || !o[c->lru] || (int32_t)o[c->lru] > thr) return 0;
    if ((o[c->mut] & 0xff) && !c->anymut) return 0;
    { uint32_t n = o[c->w] * o[c->h]; if (n < 128) return 0; return n * 2 + (o[c->alpha] ? n : 0); }
}
static void sw_scan(ref_t r, void *u) {
    uint32_t *o = OW(r); int k = sw_kind(o); (void)u;
    if (k < 0) return;
    if ((int32_t)o[sk[k].lru] > sw_max) sw_max = (int32_t)o[sk[k].lru];
    if (sw_n >= 192) return;
    { uint32_t sz = sw_cand_ok(o, k, 0x7fffffff); if (!sz) return;
      sw_c[sw_n].o = r; sw_c[sw_n].lru = (int32_t)o[sk[k].lru]; sw_c[sw_n].sz = sz; sw_c[sw_n].k = k; sw_n++; }
}
/* write one picture to the swap file (once; the copy stays valid while the picture is unchanged) and drop its pixel arrays */
static int sw_out(ref_t r, int k, uint32_t *freed) {
    const swk *c = &sk[k]; uint32_t *o = OW(r);
    uint64_t n64 = (uint64_t)o[c->w] * (uint64_t)o[c->h];
    if (n64 == 0 || n64 > UINT32_MAX / 3u) return 0;
    uint32_t n = (uint32_t)n64, hasa = o[c->alpha] != 0;
    if (!o[c->pix] || (uint32_t)ALEN(o[c->pix]) < n || (hasa && (uint32_t)ALEN(o[c->alpha]) < n)) return 0;
    if (!o[c->swp]) {
        uint32_t tot = n * 2u + (hasa ? n : 0u);
        if (tot > swap_cap || swf_end > swap_cap - tot || swf_end > 0x7fffffffu) return 0;
        if (fseek(swf, (long)swf_end, SEEK_SET) != 0 ||
            fwrite(ARR16(o[c->pix]), 2, n, swf) != n || (hasa && fwrite(ARR8(o[c->alpha]), 1, n, swf) != n)) {
            fprintf(stderr, "[swap] write failed, disabled\n"); swf_bad = 1; return -1; }
        o[c->swp] = swf_end + 1; o[c->swa] = hasa; swf_end += tot; sw_dirty = 1;
    }
    o[c->pix] = 0; o[c->alpha] = 0; *freed += n * 2u + (hasa ? n : 0u); swf_nev++;
    return 1;
}
/* find the cheapest run of neighbouring candidates whose removal (with the free gaps between them) leaves one hole of at least 'want' bytes */
#define SWR 96
typedef struct { ref_t o; uint32_t size, gap; int k; } swrun;
static swrun wr[SWR]; static int wn; static int32_t w_thr; static uint32_t w_want, w_bestcost; static ref_t w_best[SWR]; static int w_bestk[SWR], w_bestn;
static void w_close(uint32_t gapc) {
    for (int i = 0; i < wn; i++) {
        uint32_t span = wr[i].gap, cost = 0;
        for (int j = i; j < wn; j++) {
            if (j > i) span += wr[j].gap;
            span += wr[j].size; cost += wr[j].size;
            uint32_t tot = span + (j == wn - 1 ? gapc : wr[j + 1].gap);
            if (tot >= w_want) {
                if (cost < w_bestcost) { w_bestcost = cost; w_bestn = 0; for (int q = i; q <= j; q++) { w_best[w_bestn] = wr[q].o; w_bestk[w_bestn++] = wr[q].k; } }
                break;
            }
        }
    }
    wn = 0;
}
static void w_visit(ref_t r, uint32_t size, uint32_t gap, void *u) {
    (void)u;
    if (!r) { w_close(gap); return; }
    uint32_t *o = OW(r); int k = sw_kind(o);
    if (k >= 0 && sw_cand_ok(o, k, w_thr) && wn < SWR) { wr[wn].o = r; wr[wn].size = size; wr[wn].gap = gap; wr[wn].k = k; wn++; return; }
    w_close(gap);
}
static int swap_evict(uint32_t need) {
    uint32_t freed = 0, goal = need > 32768 ? need : 32768;
    if (!swap_on || swf_bad) return 0;
    if (!sk_ready) { if (!sk_setup()) { swf_bad = 1; return 0; } sk_ready = 1; }
    else if (!sk[1].cls) { if (!sk_setup()) { swf_bad = 1; return 0; } }   /* M3G classes may have been loaded since */
    if (!swf) {
        swf = fopen(swap_path, "w+b");
        if (!swf) { swf_bad = 1; fprintf(stderr, "[swap] cannot create %s\n", swap_path); return 0; }
        fprintf(stderr, "[swap] enabled: %s, up to %u KB\n", swap_path, swap_cap >> 10);
    }
    sw_n = 0; sw_max = 0; heap_each(sw_scan, NULL);
    /* a big allocation failed although enough memory is free in total: evict the cheapest group of neighbouring pictures that opens one big enough hole */
    if (heap_evict_want >= 65536) {
        for (int pass = 0; pass < 3; pass++) {
            w_thr = pass == 0 ? sw_prev2 : pass == 1 ? sw_prev1 : 0x7fffffff; w_want = heap_evict_want; w_bestcost = 0xffffffffu; w_bestn = 0; wn = 0;
            heap_each_gap(w_visit, NULL);
            if (w_bestn) {
                for (int q = 0; q < w_bestn; q++) { int r = sw_out(w_best[q], w_bestk[q], &freed); if (r < 0) return freed > 0; }
                fprintf(stderr, "[swap] opened a hole for %u KB: %d pictures, %u KB written out\n", w_want >> 10, w_bestn, freed >> 10);
                return freed > 0;
            }
        }
    }
    while (freed < goal) {
        int best = -1, i, pass;
        /* least recently used first; pictures drawn in the last two frames go only when nothing older is left */
        for (pass = 0; pass < 3 && best < 0; pass++) {
            int32_t thr = pass == 0 ? sw_prev2 : pass == 1 ? sw_prev1 : sw_max - 3;
            for (i = 0; i < sw_n; i++)
                if (sw_c[i].o && sw_c[i].lru <= thr && (best < 0 || sw_c[i].lru < sw_c[best].lru)) best = i;
        }
        if (best < 0) break;
        { ref_t r = sw_c[best].o; int k = sw_c[best].k; sw_c[best].o = 0; int res = sw_out(r, k, &freed); if (res < 0) break; }
    }
    return freed > 0;
}
static void g_swapRead(slot_t *a) {
    uint32_t off = (uint32_t)a[0]; ref_t p = a[1], al = a[2];
    if (!p) { vm_throw("java/lang/NullPointerException", NULL); return; }
    uint32_t n = (uint32_t)ALEN(p);
    if (al && (uint32_t)ALEN(al) < n) { vm_throw("java/lang/ArrayIndexOutOfBoundsException", NULL); return; }
    if (!swf || off > swf_end || (uint64_t)off > 0x7fffffffULL) { vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    /* a file opened for writing may not be readable through the same handle (the USB file service refuses it): fall back to a second, read-only handle */
    {
        int ok = 0;
        if (fseek(swf, (long)off, SEEK_SET) == 0 && fread(ARR16(p), 2, n, swf) == n && (!al || fread(ARR8(al), 1, n, swf) == n)) ok = 1;
        if (!ok) {
            fflush(swf);
            /* the USB file service keeps the tail of a written file in its own buffer until the handle is closed, so a second handle sees a short file:
               close the write handle (that flushes it on the host) and reopen in r+b; never truncate with "wb". */
            if (sw_dirty) {
                fclose(swf);
                swf = fopen(swap_path, "r+b");
                if (swf) fseek(swf, 0, SEEK_END);
                if (swr) { fclose(swr); swr = NULL; }
                sw_dirty = 0;
                if (!swf) { swf_bad = 1; fprintf(stderr, "[swap] cannot reopen %s\n", swap_path); vm_throw("java/lang/OutOfMemoryError", NULL); return; }
            }
            if (!swr) swr = fopen(swap_path, "rb");
            if (swr && fseek(swr, (long)off, SEEK_SET) == 0 && fread(ARR16(p), 2, n, swr) == n && (!al || fread(ARR8(al), 1, n, swr) == n)) ok = 1;
        }
        if (!ok) { fprintf(stderr, "[swap] read failed at %u\n", off); vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    }
    swf_nrest++; swf_restkb += (n * (al ? 3 : 2)) >> 10;
}
static void g_swapFrame(slot_t *a) { sw_prev2 = sw_prev1; sw_prev1 = (int32_t)a[0]; }
unsigned swap_stats(unsigned *rest, unsigned *restkb) { unsigned e = swf_nev; *rest = swf_nrest; *restkb = swf_restkb; swf_nev = 0; swf_nrest = 0; swf_restkb = 0; return e; }
void swap_setup(void) { if (swap_on) heap_evict_hook = swap_evict; }

/* Zero-conversion raw little-endian RGB565 byte-pair blit (UsbCast / DirectGraphics).
 * Exact 0x0000 fidelity — no transparency remap, one memcpy per clipped row. */
static void g_blit565(slot_t *a) {
    NPE(a[0]); NPE(a[6]);
    px_t *dst = ARR16(a[0]);
    int dlen = ALEN(a[0]);
    int dstr = a[1], cx0 = a[2], cy0 = a[3], cx1 = a[4], cy1 = a[5];
    const uint8_t *src = ARR8(a[6]);
    int slen = ALEN(a[6]);
    int off = a[7], scan = a[8], x = a[9], y = a[10], w = a[11], h = a[12];
    if (w <= 0 || h <= 0 || off < 0 || scan < 0 || dstr <= 0) return;
    int64_t sx0 = 0, sy0 = 0, x64 = x, y64 = y, w64 = w, h64 = h;
    if (x64 < cx0) { sx0 = (int64_t)cx0 - x64; w64 -= sx0; x64 = cx0; }
    if (y64 < cy0) { sy0 = (int64_t)cy0 - y64; h64 -= sy0; y64 = cy0; }
    if (x64 + w64 > cx1) w64 = (int64_t)cx1 - x64;
    if (y64 + h64 > cy1) h64 = (int64_t)cy1 - y64;
    if (w64 <= 0 || h64 <= 0) return;
    int64_t rowbytes = (int64_t)scan * 2;
    for (int64_t r = 0; r < h64; r++) {
        int64_t so = (int64_t)off + (sy0 + r) * rowbytes + sx0 * 2;
        int64_t doff = (y64 + r) * dstr + x64;
        if (so < 0 || w64 * 2 > (int64_t)slen - so) break;
        if (doff < 0 || w64 > (int64_t)dlen - doff) break;
        memcpy(dst + doff, src + so, (size_t)w64 * 2);
    }
}

void gfx_swap_reset(void) {
    if (swf) { fclose(swf); swf = NULL; }
    if (swr) { fclose(swr); swr = NULL; }
    sw_dirty = 0; swf_end = 0; swf_bad = 0;
    swf_nev = swf_nrest = swf_restkb = 0;
    sw_n = 0; sw_max = 0; wn = 0; w_bestn = 0;
    sw_prev1 = sw_prev2 = 0;
    sk_ready = 0; memset(sk, 0, sizeof sk);
    memset(last_geo, 0, sizeof last_geo);
    gx_alpha = 255;
    gfx_last_present = 0;
    pres_t0 = 0; pres_n = 0;
    pres_l_i = pres_l_g = pres_l_n = 0;
#ifdef JZ_PROF
    pres_snaps = 0; pres_last_snap = 0;
#endif
    gfx_fps_log = 0; gfx_err_log = 0; gfx_key_log = 0;
    gfx_diag_keys = 0; gfx_dump_poly = 0;
    gfx_soft_rot = 0;
    key_npend = 0;
    keyq_r = keyq_w = keyq_cnt = 0;
    diag_in_pump = 0;
    rel_pend_k = 0; rel_pend_raw = 0; rel_pend_ms = 0; rel_active_k = 0; rel_active_pres = 0;
#if WITH_DUMP_POLY
    dp_head = dp_count = 0;
#endif
    diag_overlay_on = 0;
    diag_free_strip();
    diag_fps = diag_fps_cnt = 0;
    diag_fps_t0 = 0;
    diag_pb_armed = 0;
    diag_pb_hold_t0 = 0;
    diag_key_exit_armed = 0;
    diag_key_exit_t0 = 0;
    diag_shot_msg[0] = 0;
    diag_shot_msg_until = 0;
    diag_shot_ok = 0;
    diag_shot_next_idx = 0;
    diag_star_down = diag_pound_down = diag_pound_swallow = 0;
    diag_star_ms = 0;
    strcpy(swap_path, "fpjvm.swp");
    gfx_midlet_w = 240; gfx_midlet_h = 320;
    gfx_lcd_w = 240; gfx_lcd_h = 320;
    gfx_scale_mode = 1;
    fs_83 = 0;
    diag_keys[0][0] = diag_keys[1][0] = 0;
    diag_kidx = 0;
    diag_err[0] = 0;
    diag_err_locked = 0;
    diag_log_n = 0;
    diag_in_log = 0;
    key_log_n = 0;
    key_in_log = 0;
    key_last_hb_ms = 0;
    key_snap_pend = 0;
    key_snap_pres = 0;
    diag_disp_cnt = 0;
    diag_pres_cnt = 0;
    diag_has_cur = -1;
}

struct { const char *key; native_fn fn; } gfx_natives[] = {
    { "javax/microedition/lcdui/Gfx.swapRead(I[S[B)V", g_swapRead },
    { "javax/microedition/lcdui/Gfx.swapFrame(I)V", g_swapFrame },
#define G "javax/microedition/lcdui/Gfx."
    { G "fillRect([SIIIIII)V", g_fillRect },
    { G "line([SIIIIIIIIIII)V", g_line },
    { G "tri([SIIIIIIIIIIII)V", g_tri },
    { G "tri2([SIIIIIIIIIIII)V", g_tri2 },
    { G "alpha(I)V", g_alpha },
    { G "poly([SIIIII[II[IIIIII)V", g_poly },
    { G "arc([SIIIIIIIIIIIII)V", g_arc },
    { G "blit([SIIIII[SI[BIIIIIII)V", g_blit },
    { G "blit565([SIIIII[BIIIIII)V", g_blit565 },
    { G "drawRGB([SIIIII[IIIIIIII)V", g_drawRGB },
    { G "getRGB([S[BI[IIIIIII)V", g_getRGB },
    { G "text([SIIIIIILjava/lang/String;IIIII)V", g_text },
    { G "stringWidth(ILjava/lang/String;II)I", g_stringWidth },
    { G "charWidth(II)I", g_charWidth },
    { G "fontInfo(II)I", g_fontInfo },
    { G "pngInfo([BII[I)I", g_pngInfo },
    { G "pngDecode([BII[S[B)I", g_pngDecode },
    { G "present([SII)I", g_present },
    { G "pollKey()I", g_pollKey },
    { G "screenW()I", g_screenW },
    { G "lcdW()I", g_lcdW },
    { G "lcdH()I", g_lcdH },
    { G "screenH()I", g_screenH },
    { G "logErr(Ljava/lang/String;)V", g_logErr },
    { G "diagDispatch(I)V", g_diagDispatch },
    { G "logKey(Ljava/lang/String;IIII)V", g_logKey },
#undef G
    { "javax/microedition/rms/Fs.read(Ljava/lang/String;)[B", g_fsRead },
    { "javax/microedition/rms/Fs.write(Ljava/lang/String;[B)Z", g_fsWrite },
    { "javax/microedition/rms/Fs.delete(Ljava/lang/String;)Z", g_fsDelete },
    { "javax/microedition/rms/Fs.exists(Ljava/lang/String;)Z", g_fsExists },
    { NULL, NULL }
};
