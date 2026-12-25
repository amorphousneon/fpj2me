/* m3g.c - software 3D renderer for javax.microedition.m3g (fixed point, no FPU needed per pixel).
   Pipeline: vertices -> clip space (int64) -> frustum clip -> screen (x,y in 1/16 pixel) -> scan conversion with
   gradients (depth, colour, texture, optional perspective correction in 16-pixel chunks). */
#include "vm.h"
#include "fpmath.h"
#ifdef FPMATH_PC
#include <math.h>
#endif

typedef uint16_t px_t;
#define ARR16(r) ((px_t *)(OW(r) + 2))
#define ARR8(r) ((uint8_t *)(OW(r) + 2))
#define ARR32(r) ((int32_t *)(OW(r) + 2))
#define ALEN(r) ((int)OW(r)[1])

typedef struct { int64_t x, y, z, w; int32_t u, v; int32_t r, g, b, a; uint8_t oc; } TV;
typedef struct { int32_t sx, sy, z; int32_t w8; int32_t u, v; int32_t r, g, b, a; } PV;

/* ---- per-call state ---- */
static px_t *C_pix; static uint16_t *C_depth; static int C_stride, C_cx0, C_cy0, C_cx1, C_cy1;
static int C_vx, C_vy, C_vw, C_vh, C_dn, C_df;
static const uint8_t *C_mask; static int C_mw, C_mh, C_mkx, C_mky, C_mws, C_mwt;
static int C_blend, C_athr, C_ztest, C_zwrite, C_cwrite, C_cull, C_wind, C_persp, C_func, C_tw, C_th, C_wrapS, C_wrapT, C_bcol;
static const px_t *C_tex; static const uint8_t *C_texA;
static int C_wm, C_hm, C_wsh;
#ifdef M3G_BENCH
extern uint64_t plat_time_ms(void);
#define NOW() ((unsigned)plat_time_ms())
static unsigned pf_pre, pf_vtx, pf_tri_loop, pf_raster, pf_rows_fast, pf_rows_gen, pf_clip, pf_clip_raster, pf_ntri, pf_nclip, pf_ntri_fast, pf_px_fast, pf_px_gen, pf_nvtx;
static int pf_in_clip;
#endif

/* ---- speed options (all default off; set from fpjvm.cfg): they trade picture quality for speed ---- */
int m3g_res_div = 0;     /* M3G: render at 1/N of the screen size, then enlarge (2..4) */
int m3g_skip_tiny = 0;   /* M3G: skip triangles smaller than N pixels */
int m3g_affine = 0;      /* M3G: 1 = affine texturing when w varies < 1/16, 2 = < 1/4, 3 = never perspective correct */
int m3d_all_float = 0;   /* Nokia M3D: 1 = convert the game's 16.16 integers to float and do everything in float (accurate, slow without FPU); 0 = integer all the way */
static int m3d_fixed;    /* set by the draw entry: 1 = integer triangle set-up */
static int C_fast;   /* per triangle: textured, opaque write, no depth, colour == texel (REPLACE or MODULATE by white) */
static int C_wshift;      /* w (Q c) -> Q8 */

static inline uint32_t f2b(float f) { union { float f; uint32_t u; } x; x.f = f; return x.u; }
static inline float b2f(int32_t b) { union { float f; int32_t u; } x; x.u = b; return x.f; }

/* ---------------- 4x4 helpers (float, only per call) ---------------- */
static void mmul(float *o, const float *a, const float *b) {
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++)
        o[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + a[i * 4 + 3] * b[12 + j];
}
/* float -> fixed with 2^c scaling, without float arithmetic */
static int32_t f2fix(float f, int c, int emax) {
    uint32_t b = f2b(f); int e = (int)((b >> 23) & 255) - 127;
    if (((b >> 23) & 255) == 0) return 0;
    uint32_t m = (b & 0x7fffff) | 0x800000; int sh = e - 23 + c; int32_t r;
    (void)emax;
    if (sh >= 0) r = sh > 7 ? 0x7fffffff : (int32_t)(m << sh); else r = -sh > 31 ? 0 : (int32_t)(m >> -sh);
    return (b >> 31) ? -r : r;
}
static int64_t f2q(float f, int q) {   /* float -> int64 with q fractional bits (q <= 40) */
    uint32_t b = f2b(f); int ex = (int)((b >> 23) & 255);
    if (ex == 0) return 0;
    uint64_t m = (b & 0x7fffff) | 0x800000; int sh = ex - 127 - 23 + q; int64_t r;
    if (sh >= 0) r = sh > 30 ? ((int64_t)1 << 62) : (int64_t)(m << sh); else r = -sh > 40 ? 0 : (int64_t)(m >> -sh);
    return (b >> 31) ? -r : r;
}

/* ---------------- clear / background ---------------- */
static inline px_t to565(int argb) { return (px_t)((((argb >> 16) & 255) >> 3) << 11 | (((argb >> 8) & 255) >> 2) << 5 | ((argb & 255) >> 3)); }

static unsigned st_calls, st_ms, st_px, st_spans;
unsigned pf_n3_ms;

/* ---- 3D frame dump (config dump_poly=1, press 0 in a game): records every N3.clear/N3.render call of the NEXT whole frame to m3gdumpN.bin */
#include <stdio.h>
extern const char *fs_dir;
static int cap_state, cap_n; static FILE *cap_f; static uint32_t cap_ids[512]; static int cap_nid;
static int cap_stopreq, cap_frames, cap_cnt; static uint32_t cap_hash[512];
void m3g_cap_arm(void) { if (!cap_state) { cap_state = 1; cap_stopreq = 0; cap_frames = 0; } }
void m3g_cap_stop(void) { if (cap_state == 1) cap_state = 0; else if (cap_state == 3) { fclose(cap_f); cap_f = NULL; cap_state = 0; } else if (cap_state == 2) cap_stopreq = 1; }
static void cap_w(int v) { fwrite(&v, 4, 1, cap_f); }
static void cap_arr(int id, int esz, int withdata) {
    int len = ALEN(id); uint32_t h = 2166136261u;
    if (withdata) { const uint8_t *q = ARR8(id); size_t nb = (size_t)esz * len; for (size_t i = 0; i < nb; i++) h = (h ^ q[i]) * 16777619u; }
    for (int i = 0; i < cap_nid; i++) if (cap_ids[i] == (uint32_t)id) { if (cap_hash[i] == h) return; cap_hash[i] = h; goto write; }
    if (cap_nid < 512) { cap_hash[cap_nid] = h; cap_ids[cap_nid++] = id; }
write:
    cap_w(3); cap_w(id); cap_w(esz); cap_w(len); cap_w(withdata);
    if (withdata) fwrite(ARR8(id), esz, len, cap_f);
}
void m3g_cap_frame(void) {
    if (cap_state == 3) {
        /* search mode: keep only once a heavy frame (scene rebuild, >=40 renders) was seen, then record 3 more frames */
        if (cap_cnt >= 40) { cap_state = 2; cap_frames = 117; cap_nid = 0; cap_w(8); return; }
        fclose(cap_f); { char pth[300]; snprintf(pth, sizeof pth, "%sm3gdump%d.bin", fs_dir, (cap_n + 9) % 10); cap_f = fopen(pth, "wb"); if (!cap_f) cap_state = 0; } cap_nid = 0; cap_cnt = 0; return;
    }
    if (cap_state == 2) { cap_w(8); cap_nid = 0; if (cap_stopreq || ++cap_frames >= 120) { cap_w(9); fclose(cap_f); cap_f = NULL; cap_state = 0; } return; }
    if (cap_state != 1) return;
    char pth[300]; snprintf(pth, sizeof pth, "%sm3gdump%d.bin", fs_dir, cap_n++ % 10);
    cap_f = fopen(pth, "wb"); if (!cap_f) { cap_state = 0; return; }
    cap_state = 3; cap_nid = 0; cap_cnt = 0;
}
static void cap_clear_rec(slot_t *a) {
    if ((cap_state != 2 && cap_state != 3) || !cap_f) return;
    cap_w(1); for (int i = 0; i < 10; i++) cap_w(a[i]);
    cap_arr(a[0], 2, 0); if (a[1]) cap_arr(a[1], 2, 0);
}
static void cap_render(slot_t *a) {
    static const int esz[13] = { 2, 2, 4, 4, 2, 1, 1, 2, 1, 2, 1, 4, 4 };
    if ((cap_state != 2 && cap_state != 3) || !cap_f) return;
    cap_cnt++;
    for (int i = 0; i < 13; i++) if (a[i]) cap_arr(a[i], esz[i], i >= 2);
    cap_w(2); for (int i = 0; i < 13; i++) cap_w(a[i]);
}
/* 16-bit rectangle fill using 32-bit stores (full-width rows are filled as one run) */
static void fill_run(uint16_t *r, int n, uint16_t c, uint32_t c2) {
    if (((uintptr_t)r & 2) && n > 0) { *r++ = c; n--; }
    for (; n >= 8; n -= 8, r += 8) { uint32_t *w = (uint32_t *)r; w[0] = c2; w[1] = c2; w[2] = c2; w[3] = c2; }
    for (; n >= 2; n -= 2, r += 2) *(uint32_t *)r = c2;
    if (n) *r = c;
}
static void fill16(uint16_t *base, int stride, int x0, int y0, int x1, int y1, uint16_t c) {
    if (x1 <= x0 || y1 <= y0) return;
    uint32_t c2 = (uint32_t)c | ((uint32_t)c << 16);
    if (x0 == 0 && x1 == stride) { fill_run(base + y0 * stride, stride * (y1 - y0), c, c2); return; }
    for (int y = y0; y < y1; y++) fill_run(base + y * stride + x0, x1 - x0, c, c2);
}

/* ---- low-resolution 3D (speed option m3g_res_div): 3D is drawn into a scratch buffer 1/N of the screen size and enlarged into the real target at releaseTarget ---- */
static int lr_on, lr_init, lr_sw, lr_sh, lr_rstride, lr_rh, lr_bx0, lr_by0, lr_bx1, lr_by1;
static px_t *lr_pix, *lr_rpix; static uint16_t *lr_dep;
static void n3_opt(slot_t *a) { a[0] = a[0] == 0 ? m3g_res_div : 0; }
/* a: pix, stride, height, clip x0 y0 x1 y1 of the target; returns 1 when the low-resolution mode is active for this bind */
static void n3_lrbind(slot_t *a) {
    int D = m3g_res_div; lr_on = 0; lr_init = 0;
    px_t *rp = a[0] ? ARR16(a[0]) : NULL; int stride = a[1], h = a[2], x0 = a[3], y0 = a[4], x1 = a[5], y1 = a[6];
    a[0] = 0;
    if (D < 2 || D > 8 || !rp || stride <= 0 || h <= 0) return;
    int sw = (stride + D - 1) / D, sh = (h + D - 1) / D;
    if (sw != lr_sw || sh != lr_sh || !lr_pix) {
        free(lr_pix); free(lr_dep); lr_pix = NULL; lr_dep = NULL; lr_sw = lr_sh = 0;
        if (!plat_can_alloc((size_t)sw * sh * 2 + 256)) return;
        lr_pix = malloc((size_t)sw * sh * 2);
        if (!lr_pix || !plat_can_alloc((size_t)sw * sh * 2 + 256)) { free(lr_pix); lr_pix = NULL; return; }
        lr_dep = malloc((size_t)sw * sh * 2);
        if (!lr_dep) { free(lr_pix); lr_pix = NULL; return; }
        lr_sw = sw; lr_sh = sh;
    }
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > stride) x1 = stride; if (y1 > h) y1 = h;
    if (x1 <= x0 || y1 <= y0) return;
    lr_rpix = rp; lr_rstride = stride; lr_rh = h; lr_bx0 = x0; lr_by0 = y0; lr_bx1 = x1; lr_by1 = y1; lr_on = 1; a[0] = 1;
}
/* first drawing operation after the bind: take the picture that is already there (nearest sample of each NxN block) unless it will be overwritten */
static void lr_ensure(int copy_old) {
    if (lr_init) return;
    lr_init = 1;
    if (!copy_old) return;
    int D = m3g_res_div;
    for (int y = lr_by0 / D; y < (lr_by1 + D - 1) / D; y++) {
        int ry = y * D + D / 2; if (ry >= lr_rh) ry = lr_rh - 1;
        const px_t *src = lr_rpix + ry * lr_rstride; px_t *dst = lr_pix + y * lr_sw;
        for (int x = lr_bx0 / D; x < (lr_bx1 + D - 1) / D; x++) { int rx = x * D + D / 2; if (rx >= lr_rstride) rx = lr_rstride - 1; dst[x] = src[rx]; }
    }
}
static void n3_lrrelease(slot_t *a) {
    (void)a;
    if (!lr_on) return;
    lr_on = 0;
    if (!lr_init) return;
    int D = m3g_res_div;
    for (int y = lr_by0; y < lr_by1; y++) {
        px_t *dst = lr_rpix + y * lr_rstride;
        if (y > lr_by0 && y % D != 0) { memcpy(dst + lr_bx0, dst - lr_rstride + lr_bx0, (size_t)(lr_bx1 - lr_bx0) * sizeof(px_t)); continue; }
        int sy = y / D; if (sy >= lr_sh) sy = lr_sh - 1;
        const px_t *src = lr_pix + sy * lr_sw; int x = lr_bx0;
        if (D == 2) {
            if (((uintptr_t)(dst + x) & 2u) != 0) { dst[x] = src[x >> 1]; x++; }
            for (; x + 1 < lr_bx1; x += 2) {
                if (x & 1) { dst[x] = src[x >> 1]; dst[x + 1] = src[(x + 1) >> 1]; }
                else { uint32_t v = src[x >> 1]; *(uint32_t *)(dst + x) = v | (v << 16); }
            }
            if (x < lr_bx1) dst[x] = src[x >> 1];
        } else {
            for (; x < lr_bx1; x++) dst[x] = src[x / D];
        }
    }
}
static void n3_clear(slot_t *a) {
    if (!a[0]) { vm_throw("java/lang/NullPointerException", NULL); return; }
    cap_clear_rec(a);
    px_t *p = ARR16(a[0]); int stride = a[2], x0 = a[3], y0 = a[4], x1 = a[5], y1 = a[6], argb = a[7], cc = a[8], dc = a[9];
    px_t c = to565(argb);
    uint16_t *dp = a[1] ? (uint16_t *)ARR16(a[1]) : NULL;
    if (lr_on) {
        int D = m3g_res_div;
        lr_ensure(!(cc && x0 <= lr_bx0 && y0 <= lr_by0 && x1 >= lr_bx1 && y1 >= lr_by1));
        p = lr_pix; dp = a[1] ? lr_dep : NULL; stride = lr_sw; x0 /= D; y0 /= D; x1 = (x1 + D - 1) / D; y1 = (y1 + D - 1) / D;
    }
    if (cc) fill16(p, stride, x0, y0, x1, y1, c);
    if (dc && dp) fill16(dp, stride, x0, y0, x1, y1, 0xffff);
}
static void n3_bg(slot_t *a) {
    if (!a[0] || !a[10]) return;
    px_t *p = ARR16(a[0]); int stride = a[1], x0 = a[2], y0 = a[3], x1 = a[4], y1 = a[5], vx = a[6], vy = a[7];
    px_t *ip = ARR16(a[10]); uint8_t *ia = a[11] ? ARR8(a[11]) : NULL; int iw = a[12], ih = a[13], cx = a[14], cy = a[15], cw = a[16], ch = a[17], rx = a[18], ry = a[19];
    (void)cw; (void)ch;
    if (iw <= 0 || ih <= 0 || stride <= 0 || (int64_t)ALEN(a[10]) < (int64_t)iw * ih || (ia && (int64_t)ALEN(a[11]) < (int64_t)iw * ih)) return;
    int D = 1, xs0 = x0, ys0 = y0, xs1 = x1, ys1 = y1;
    if (lr_on) {
        D = m3g_res_div; lr_ensure(1);
        p = lr_pix; stride = lr_sw; xs0 = x0 / D; ys0 = y0 / D; xs1 = (x1 + D - 1) / D; ys1 = (y1 + D - 1) / D;
    }
    for (int y = ys0; y < ys1; y++) {
        int ay = D > 1 ? y * D + D / 2 : y; if (ay >= y1) ay = y1 - 1; if (ay < y0) ay = y0;
        int sy = ay - vy + cy; if (ry) { sy %= ih; if (sy < 0) sy += ih; } else if (sy < 0 || sy >= ih) continue;
        for (int x = xs0; x < xs1; x++) {
            int ax = D > 1 ? x * D + D / 2 : x; if (ax >= x1) ax = x1 - 1; if (ax < x0) ax = x0;
            int sx = ax - vx + cx; if (rx) { sx %= iw; if (sx < 0) sx += iw; } else if (sx < 0 || sx >= iw) continue;
            int o = sy * iw + sx; if (ia && ia[o] < 128) continue;
            p[y * stride + x] = ip[o];
        }
    }
}

/* ---------------- rasteriser ---------------- */
static inline px_t blend565(px_t d, int r, int g, int b, int al, int mode) {
    int dr = (d >> 11) << 3, dg = ((d >> 5) & 63) << 2, db = (d & 31) << 3;
    switch (mode) {
    case 64: dr += ((r - dr) * al) >> 8; dg += ((g - dg) * al) >> 8; db += ((b - db) * al) >> 8; break;   /* ALPHA */
    case 65: dr += (r * al) >> 8; dg += (g * al) >> 8; db += (b * al) >> 8; break;                         /* ALPHA_ADD */
    case 66: dr = (dr * r) >> 8; dg = (dg * g) >> 8; db = (db * b) >> 8; break;                            /* MODULATE */
    case 67: dr = (dr * r) >> 7; dg = (dg * g) >> 7; db = (db * b) >> 7; break;                            /* MODULATE_X2 */
    default: dr = r; dg = g; db = b; break;
    }
    if (dr > 255) dr = 255; if (dg > 255) dg = 255; if (db > 255) db = 255;
    if (dr < 0) dr = 0; if (dg < 0) dg = 0; if (db < 0) db = 0;
    return (px_t)((dr >> 3) << 11 | (dg >> 2) << 5 | (db >> 3));
}

typedef struct { int64_t v0, dx, dy; } Grad;

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

#ifdef M3G_STATS
static struct { char k[64]; unsigned long px, tris; } stt[64]; static int nstt;
static int stt_cur; static unsigned long stt_flat, stt_white;
static void stt_sel(const char *k) { for (int i = 0; i < nstt; i++) if (!strcmp(stt[i].k, k)) { stt_cur = i; return; } strcpy(stt[nstt].k, k); stt_cur = nstt++; }
unsigned long st_nv_sum, st_ni_sum, st_calls_h;
void m3g_stats_dump(void) { fprintf(stderr, "STAT calls=%lu verts_transformed=%lu indices=%lu\n", st_calls_h, st_nv_sum, st_ni_sum); fprintf(stderr, "STAT flat=%lu white=%lu\n", stt_flat, stt_white); for (int i = 0; i < nstt; i++) fprintf(stderr, "STAT %-50s tris=%lu px=%lu\n", stt[i].k, stt[i].tris, stt[i].px); }
#endif
#ifdef M3G_STATS
__attribute__((constructor)) static void m3g_stats_ctor(void) { atexit(m3g_stats_dump); }
#endif
/* flat-colour MODULATE: out = tex * colour per channel, exactly as the generic path computes it, via three small tables */
static uint16_t LUT_R[32], LUT_G[64], LUT_B[32]; static int lut_key = -1;
static void lut_prepare(int r, int g, int b) {
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    int key = r | g << 8 | b << 16; if (key == lut_key) return;
    lut_key = key;
    for (int i = 0; i < 32; i++) { int t = i << 3; t |= t >> 5; LUT_R[i] = (uint16_t)(((r * (t + 1)) >> 8 >> 3) << 11); LUT_B[i] = (uint16_t)(((b * (t + 1)) >> 8) >> 3); }
    for (int i = 0; i < 64; i++) { int t = i << 2; t |= t >> 6; LUT_G[i] = (uint16_t)((((g * (t + 1)) >> 8) >> 2) << 5); }
}
/* Gouraud MODULATE: per pixel out = texel * interpolated colour; same arithmetic as the generic path, via expanded-texel tables */
static uint16_t TX_R[32], TX_G[64], TX_B[32]; static int tx_init;
static void tx_prepare(void) {
    if (tx_init) return; tx_init = 1;
    for (int i = 0; i < 32; i++) { int t = i << 3; t |= t >> 5; TX_R[i] = (uint16_t)(t + 1); TX_B[i] = (uint16_t)(t + 1); }
    for (int i = 0; i < 64; i++) { int t = i << 2; t |= t >> 6; TX_G[i] = (uint16_t)(t + 1); }
}
/* r = 2^31 / q without a division (they cost ~0.5 us here): 8-bit table of the normalised divisor + one Newton step (error < 2^-15) */
static uint32_t rcp_tab[128]; static int rcp_init;
static void rcp_prepare(void) {
    if (rcp_init) return; rcp_init = 1;
    for (int i = 0; i < 128; i++) { uint64_t m = ((uint64_t)(128 + i) << 24) + (1u << 23); rcp_tab[i] = (uint32_t)(((uint64_t)1 << 62) / m); }
}
static inline uint32_t rcp31(int64_t q) {
    if (q <= 0) return 0x7fffffffu;
    if (q > 0x7fffffff) q = 0x7fffffff;
    uint32_t qq = (uint32_t)q;
    int sh = __builtin_clz(qq);
    uint32_t m = qq << sh;                       /* [2^31, 2^32) */
    uint32_t y = rcp_tab[(m >> 24) - 128];       /* ~ 2^62 / m */
    int64_t e = ((int64_t)1 << 62) - (int64_t)((uint64_t)m * y);
    y += (uint32_t)(((int64_t)y * (int32_t)(e >> 32)) >> 30);
    uint32_t r = y >> (31 - sh);
    return r > 0x7fffffffu ? 0x7fffffffu : r;
}
static const int chunk_rc[17] = { 0, 65536, 32768, 21845, 16384, 13107, 10923, 9362, 8192, 7282, 6554, 5958, 5461, 5041, 4681, 4369, 4096 };
static inline px_t blend_tex(unsigned d, unsigned t, int ta) {
    int al = ta + (ta >> 7);
    int dr = (d >> 11) << 3, dg = ((d >> 5) & 63) << 2, db = (d & 31) << 3;
    int tr = (t >> 11) << 3, tg = ((t >> 5) & 63) << 2, tb = (t & 31) << 3; tr |= tr >> 5; tg |= tg >> 6; tb |= tb >> 5;
    dr += ((tr - dr) * al) >> 8; dg += ((tg - dg) * al) >> 8; db += ((tb - db) * al) >> 8;
    return (px_t)((dr >> 3) << 11 | (dg >> 2) << 5 | (db >> 3));
}
static void draw_span(int y, int xs, int xe, int z, int dzdx, int r, int dr, int g, int dg, int b, int db, int al, int dal,
                      int64_t U, int64_t dU, int64_t V, int64_t dV, int64_t Q, int64_t dQ, int ush) {
    px_t *row = C_pix + y * C_stride; uint16_t *drow = C_depth ? C_depth + y * C_stride : NULL;
    const int tex = C_func >= 0;
#ifdef M3G_STATS
    stt[stt_cur].px += xe - xs;
#endif
#ifdef M3G_BENCH
    if (C_fast) pf_px_fast += xe - xs; else pf_px_gen += xe - xs;
#endif
    int x = xs; st_spans++; st_px += (unsigned)(xe - xs);
    /* perspective: the chunk start values are carried over from the previous chunk's end (same expression), so each
       chunk costs one 32-bit division and a few 32x32->64 multiplies (no 64-bit divisions: they are very slow here) */
    int pu0 = 0, pv0 = 0;
    if (tex && C_persp) {
        int us = (ush >= 0 && ush < 31) ? (31 - ush) : 0;
        uint32_t r0 = rcp31(Q);
        pu0 = (int)(((int64_t)(int32_t)U * (int32_t)r0 >> us) << 8); pv0 = (int)(((int64_t)(int32_t)V * (int32_t)r0 >> us) << 8);
    }
    while (x < xe) {
        int n = xe - x; if (n > 16) n = 16;
        /* texture coordinates (Q16 texel) at chunk start and per-pixel step */
        int tu = 0, tv = 0, tdu = 0, tdv = 0;
        if (tex) {
            if (C_persp) {
                int us = (ush >= 0 && ush < 31) ? (31 - ush) : 0;
                uint32_t r1 = rcp31(Q + dQ * n);
                int u1 = (int)(((int64_t)(int32_t)(U + dU * n) * (int32_t)r1 >> us) << 8);
                int v1 = (int)(((int64_t)(int32_t)(V + dV * n) * (int32_t)r1 >> us) << 8);
                int du = (int)((unsigned)u1 - (unsigned)pu0), dv = (int)((unsigned)v1 - (unsigned)pv0);
                tu = pu0; tv = pv0;
                if (n == 16) { tdu = du >> 4; tdv = dv >> 4; }
                else { int rc = chunk_rc[n]; tdu = (int)(((int64_t)du * rc) >> 16); tdv = (int)(((int64_t)dv * rc) >> 16); }
                pu0 = u1; pv0 = v1;
            } else { tu = (int)(U << 8); tv = (int)(V << 8); tdu = (int)(dU << 8); tdv = (int)(dV << 8); }
        }
        if (C_fast) {
            const px_t *tx = C_tex; const int wm = C_wm, hm = C_hm, wsh = C_wsh;
            if (C_fast == 4) {
                /* alpha-blended REPLACE texture (skybox, glows): same maths as the generic path (texel alpha, ALPHA blend), no per-pixel switch */
                const int tw1 = C_tw - 1, th1 = C_th - 1, ws = C_wrapS, wt = C_wrapT, zt = C_ztest && drow, zw = C_zwrite && drow;
                const uint8_t *ta8 = C_texA;
                if (ws && wt && zt && !zw) {
                    /* clamp wrap, depth test without write (skybox, glows): the clamp is skipped when the chunk's two ends are inside
                       the texture (u and v are linear within a chunk); texel alpha handled exactly as in the generic loop below */
                    int ue = tu + tdu * (n - 1), ve = tv + tdv * (n - 1);
                    int inb = ((unsigned)tu < (unsigned)(tw1 + 1) << 16) & ((unsigned)ue < (unsigned)(tw1 + 1) << 16)
                            & ((unsigned)tv < (unsigned)(th1 + 1) << 16) & ((unsigned)ve < (unsigned)(th1 + 1) << 16);
#define SKY_PX(UI, VI) \
                    if (drow[x] >= (uint16_t)(z >> 8)) { \
                        int o = ((VI) << wsh) + (UI); unsigned t = tx[o]; int ta = ta8 ? ta8[o] : 255; \
                        if (ta == 255) row[x] = (px_t)t; \
                        else if (ta) row[x] = blend_tex(row[x], t, ta); \
                    }
                    if (inb) {
                        for (int i = 0; i < n; i++, x++) { SKY_PX(tu >> 16, tv >> 16) z += dzdx; tu += tdu; tv += tdv; }
                    } else {
                        for (int i = 0; i < n; i++, x++) { SKY_PX(clampi(tu >> 16, 0, tw1), clampi(tv >> 16, 0, th1)) z += dzdx; tu += tdu; tv += tdv; }
                    }
#undef SKY_PX
                    U += dU * n; V += dV * n; Q += dQ * n;
                    continue;
                }
                for (int i = 0; i < n; i++, x++) {
                    uint16_t z16 = (uint16_t)(z >> 8);
                    if (!(zt && drow[x] < z16)) {
                        int ui = tu >> 16, vi = tv >> 16;
                        if (ws) ui = clampi(ui, 0, tw1); else ui &= wm;
                        if (wt) vi = clampi(vi, 0, th1); else vi &= hm;
                        int o = (vi << wsh) + ui; unsigned t = tx[o]; int ta = ta8 ? ta8[o] : 255;
                        if (ta == 255) row[x] = (px_t)t;
                        else if (ta) {
                            int al = ta + (ta >> 7); unsigned d = row[x];
                            int dr = (d >> 11) << 3, dg = ((d >> 5) & 63) << 2, db = (d & 31) << 3;
                            int tr = (t >> 11) << 3, tg = ((t >> 5) & 63) << 2, tb = (t & 31) << 3; tr |= tr >> 5; tg |= tg >> 6; tb |= tb >> 5;
                            dr += ((tr - dr) * al) >> 8; dg += ((tg - dg) * al) >> 8; db += ((tb - db) * al) >> 8;
                            row[x] = (px_t)((dr >> 3) << 11 | (dg >> 2) << 5 | (db >> 3));
                        }
                        if (zw) drow[x] = z16;
                    }
                    z += dzdx; tu += tdu; tv += tdv;
                }
                U += dU * n; V += dV * n; Q += dQ * n;
                continue;
            }
            if ((C_ztest || C_zwrite) && drow) {
                /* depth-tested fast path: same colour maths as the fast modes, one depth compare per pixel */
                const int tw1 = C_tw - 1, th1 = C_th - 1, ws = C_wrapS, wt = C_wrapT, mode = C_fast, zt = C_ztest, zw = C_zwrite;
                /* specialised loops for the common case (repeat wrap, depth test + write): same maths, no per-pixel mode switches */
#define DLOOP(MODE, CLAMPC) \
                for (int i = 0; i < n; i++, x++) { \
                    uint16_t z16 = (uint16_t)(z >> 8); \
                    if (drow[x] >= z16) { \
                        unsigned t = tx[(((tv >> 16) & hm) << wsh) + ((tu >> 16) & wm)]; px_t p; \
                        if (MODE == 1) p = (px_t)t; \
                        else if (MODE == 2) p = (px_t)(LUT_R[t >> 11] | LUT_G[(t >> 5) & 63] | LUT_B[t & 31]); \
                        else { \
                            int cr = r >> 16, cg = g >> 16, cb = b >> 16; \
                            if (CLAMPC) { \
                                if ((unsigned)cr > 255u) cr = cr < 0 ? 0 : 255; \
                                if ((unsigned)cg > 255u) cg = cg < 0 ? 0 : 255; \
                                if ((unsigned)cb > 255u) cb = cb < 0 ? 0 : 255; \
                            } \
                            p = (px_t)((((cr * TX_R[t >> 11]) >> 11) << 11) | (((cg * TX_G[(t >> 5) & 63]) >> 10) << 5) | ((cb * TX_B[t & 31]) >> 11)); \
                        } \
                        row[x] = p; drow[x] = z16; \
                    } \
                    z += dzdx; tu += tdu; tv += tdv; if (MODE == 3) { r += dr; g += dg; b += db; } \
                }
                if (!ws && !wt && zt && zw) {
                    if (mode == 1) { DLOOP(1, 0) }
                    else if (mode == 2) { DLOOP(2, 0) }
                    else {
                        int re = r + dr * (n - 1), ge = g + dg * (n - 1), be = b + db * (n - 1);
                        int inr = ((unsigned)(r >> 16) <= 255u) & ((unsigned)(g >> 16) <= 255u) & ((unsigned)(b >> 16) <= 255u)
                                & ((unsigned)(re >> 16) <= 255u) & ((unsigned)(ge >> 16) <= 255u) & ((unsigned)(be >> 16) <= 255u);
                        if (inr) { DLOOP(3, 0) } else { DLOOP(3, 1) }
                    }
                    U += dU * n; V += dV * n; Q += dQ * n;
                    continue;
                }
#undef DLOOP
                for (int i = 0; i < n; i++, x++) {
                    uint16_t z16 = (uint16_t)(z >> 8);
                    if (!(zt && drow[x] < z16)) {
                        int ui = tu >> 16, vi = tv >> 16;
                        if (ws) ui = clampi(ui, 0, tw1); else ui &= wm;
                        if (wt) vi = clampi(vi, 0, th1); else vi &= hm;
                        unsigned t = tx[(vi << wsh) + ui]; px_t p;
                        if (mode == 1) p = (px_t)t;
                        else if (mode == 2) p = (px_t)(LUT_R[t >> 11] | LUT_G[(t >> 5) & 63] | LUT_B[t & 31]);
                        else {
                            int cr = r >> 16, cg = g >> 16, cb = b >> 16;
                            if ((unsigned)cr > 255u) cr = cr < 0 ? 0 : 255;
                            if ((unsigned)cg > 255u) cg = cg < 0 ? 0 : 255;
                            if ((unsigned)cb > 255u) cb = cb < 0 ? 0 : 255;
                            p = (px_t)((((cr * TX_R[t >> 11]) >> 11) << 11) | (((cg * TX_G[(t >> 5) & 63]) >> 10) << 5) | ((cb * TX_B[t & 31]) >> 11));
                        }
                        row[x] = p; if (zw) drow[x] = z16;
                    }
                    z += dzdx; tu += tdu; tv += tdv; r += dr; g += dg; b += db;
                }
                U += dU * n; V += dV * n; Q += dQ * n;
                continue;
            }
            if (C_fast == 3) {
                /* clamp-free when the colour stays inside 0..255 over the whole chunk (it is linear, so the ends decide) */
                int re = r + dr * (n - 1), ge = g + dg * (n - 1), be = b + db * (n - 1);
                int inr = ((unsigned)(r >> 16) <= 255u) & ((unsigned)(g >> 16) <= 255u) & ((unsigned)(b >> 16) <= 255u)
                        & ((unsigned)(re >> 16) <= 255u) & ((unsigned)(ge >> 16) <= 255u) & ((unsigned)(be >> 16) <= 255u);
                int i = 0;
                if (inr) {
                    if (((uintptr_t)(row + x) & 2) && n > 0) {      /* align the destination to 32 bits */
                        unsigned t = tx[(((tv >> 16) & hm) << wsh) + ((tu >> 16) & wm)];
                        row[x++] = (px_t)((((r >> 16) * TX_R[t >> 11]) >> 11 << 11) | ((((g >> 16) * TX_G[(t >> 5) & 63]) >> 10) << 5) | (((b >> 16) * TX_B[t & 31]) >> 11));
                        tu += tdu; tv += tdv; r += dr; g += dg; b += db; i = 1;
                    }
                    for (; i + 1 < n; i += 2) {
                        unsigned t0 = tx[(((tv >> 16) & hm) << wsh) + ((tu >> 16) & wm)]; tu += tdu; tv += tdv;
                        unsigned t1 = tx[(((tv >> 16) & hm) << wsh) + ((tu >> 16) & wm)]; tu += tdu; tv += tdv;
                        int r0 = r >> 16, g0 = g >> 16, b0 = b >> 16; r += dr; g += dg; b += db;
                        int r1 = r >> 16, g1 = g >> 16, b1 = b >> 16; r += dr; g += dg; b += db;
                        uint32_t p0 = (((r0 * TX_R[t0 >> 11]) >> 11) << 11) | (((g0 * TX_G[(t0 >> 5) & 63]) >> 10) << 5) | ((b0 * TX_B[t0 & 31]) >> 11);
                        uint32_t p1 = (((r1 * TX_R[t1 >> 11]) >> 11) << 11) | (((g1 * TX_G[(t1 >> 5) & 63]) >> 10) << 5) | ((b1 * TX_B[t1 & 31]) >> 11);
                        *(uint32_t *)(row + x) = p0 | (p1 << 16); x += 2;
                    }
                }
                for (; i < n; i++) {
                    unsigned t = tx[(((tv >> 16) & hm) << wsh) + ((tu >> 16) & wm)];
                    int cr = r >> 16, cg = g >> 16, cb = b >> 16;
                    if ((unsigned)cr > 255u) cr = cr < 0 ? 0 : 255;
                    if ((unsigned)cg > 255u) cg = cg < 0 ? 0 : 255;
                    if ((unsigned)cb > 255u) cb = cb < 0 ? 0 : 255;
                    row[x++] = (px_t)((((cr * TX_R[t >> 11]) >> 11) << 11) | (((cg * TX_G[(t >> 5) & 63]) >> 10) << 5) | ((cb * TX_B[t & 31]) >> 11));
                    tu += tdu; tv += tdv; r += dr; g += dg; b += db;
                }
            } else if (C_fast == 2 && !C_wrapS && !C_wrapT) {
                for (int i = 0; i < n; i++) {
                    unsigned t = tx[(((tv >> 16) & hm) << wsh) + ((tu >> 16) & wm)];
                    row[x++] = (px_t)(LUT_R[t >> 11] | LUT_G[(t >> 5) & 63] | LUT_B[t & 31]); tu += tdu; tv += tdv;
                }
            } else if (C_fast == 2) {
                const int tw1 = C_tw - 1, th1 = C_th - 1, ws = C_wrapS, wt = C_wrapT;
                for (int i = 0; i < n; i++) {
                    int ui = tu >> 16, vi = tv >> 16;
                    if (ws) ui = clampi(ui, 0, tw1); else ui &= wm;
                    if (wt) vi = clampi(vi, 0, th1); else vi &= hm;
                    unsigned t = tx[(vi << wsh) + ui]; row[x++] = (px_t)(LUT_R[t >> 11] | LUT_G[(t >> 5) & 63] | LUT_B[t & 31]); tu += tdu; tv += tdv;
                }
            } else if (!C_wrapS && !C_wrapT) {
                int i = 0;
                if (((uintptr_t)(row + x) & 2) && n > 0) { row[x++] = tx[(((tv >> 16) & hm) << wsh) + ((tu >> 16) & wm)]; tu += tdu; tv += tdv; i = 1; }
                for (; i + 1 < n; i += 2) {
                    unsigned t0 = tx[(((tv >> 16) & hm) << wsh) + ((tu >> 16) & wm)]; tu += tdu; tv += tdv;
                    unsigned t1 = tx[(((tv >> 16) & hm) << wsh) + ((tu >> 16) & wm)]; tu += tdu; tv += tdv;
                    *(uint32_t *)(row + x) = t0 | (t1 << 16); x += 2;
                }
                for (; i < n; i++) { row[x++] = tx[(((tv >> 16) & hm) << wsh) + ((tu >> 16) & wm)]; tu += tdu; tv += tdv; }
            } else {
                const int tw1 = C_tw - 1, th1 = C_th - 1, ws = C_wrapS, wt = C_wrapT;
                for (int i = 0; i < n; i++) {
                    int ui = tu >> 16, vi = tv >> 16;
                    if (ws) ui = clampi(ui, 0, tw1); else ui &= wm;
                    if (wt) vi = clampi(vi, 0, th1); else vi &= hm;
                    row[x++] = tx[(vi << wsh) + ui]; tu += tdu; tv += tdv;
                }
            }
            U += dU * n; V += dV * n; Q += dQ * n;
            continue;
        }
        for (int i = 0; i < n; i++, x++) {
            int zz = z >> 8;
            if (C_ztest && drow && drow[x] < (uint16_t)zz) goto next;
            {
                int cr = clampi(r >> 16, 0, 255), cg = clampi(g >> 16, 0, 255), cb = clampi(b >> 16, 0, 255), ca = clampi(al >> 16, 0, 255);
                if (tex) {
                    int ui = tu >> 16, vi = tv >> 16, o;
                    if (C_wrapS) ui = clampi(ui, 0, C_tw - 1); else ui &= C_wm;
                    if (C_wrapT) vi = clampi(vi, 0, C_th - 1); else vi &= C_hm;
                    o = (vi << C_wsh) + ui;
                    px_t t = C_tex[o]; int ta = C_texA ? C_texA[o] : 255;
                    int tr = (t >> 11) << 3, tg = ((t >> 5) & 63) << 2, tb = (t & 31) << 3;
                    tr |= tr >> 5; tg |= tg >> 6; tb |= tb >> 5;
                    switch (C_func) {
                    case 228: cr = tr; cg = tg; cb = tb; ca = ta; break;                                       /* REPLACE */
                    case 226: cr = (cr * (255 - ta) + tr * ta) / 255; cg = (cg * (255 - ta) + tg * ta) / 255; cb = (cb * (255 - ta) + tb * ta) / 255; break; /* DECAL */
                    case 224: cr = clampi(cr + tr, 0, 255); cg = clampi(cg + tg, 0, 255); cb = clampi(cb + tb, 0, 255); ca = ca * ta / 255; break; /* ADD */
                    case 225: {                                                                                /* BLEND */
                        int bR = (C_bcol >> 16) & 255, bG = (C_bcol >> 8) & 255, bB = C_bcol & 255;
                        cr = (cr * (255 - tr) + bR * tr) / 255; cg = (cg * (255 - tg) + bG * tg) / 255; cb = (cb * (255 - tb) + bB * tb) / 255; ca = ca * ta / 255; break; }
                    default: cr = (cr * (tr + 1)) >> 8; cg = (cg * (tg + 1)) >> 8; cb = (cb * (tb + 1)) >> 8; ca = (ca * (ta + 1)) >> 8; break;   /* MODULATE */
                    }
                    if (C_mask) {
                        int mi = (int)(((int64_t)tu * C_mkx) >> 32), mj = (int)(((int64_t)tv * C_mky) >> 32);
                        if (C_mws) mi = clampi(mi, 0, C_mw - 1); else mi &= C_mw - 1;
                        if (C_mwt) mj = clampi(mj, 0, C_mh - 1); else mj &= C_mh - 1;
                        ca = ca * C_mask[mj * C_mw + mi] / 255;
                    }
                }
                if (ca < C_athr || (C_athr == 0 && ca == 0 && C_blend != 68 && 0)) goto next;
                if (C_athr > 0 && ca < C_athr) goto next;
                if (C_cwrite) {
                    if (C_blend == 68) row[x] = (px_t)((cr >> 3) << 11 | (cg >> 2) << 5 | (cb >> 3));
                    else if (C_blend == 64 && ca == 0) goto skipcol;
                    else row[x] = blend565(row[x], cr, cg, cb, ca + (ca >> 7), C_blend);
                }
                skipcol:
                if (C_zwrite && drow) drow[x] = (uint16_t)zz;
            }
        next:
            z += dzdx; r += dr; g += dg; b += db; al += dal; tu += tdu; tv += tdv;
        }
        U += dU * n; V += dV * n; Q += dQ * n;
    }
}

#ifdef M3G_STATS
static int g_dummy_cc;
#endif

/* ---- exact fast replacements for the per-triangle 64-bit divisions (bit-identical to C's truncating '/') ---- */
static inline uint64_t mulhi62(uint64_t n, uint64_t R) {          /* (n*R) >> 62, 128-bit product built from 32-bit parts */
    uint32_t nl = (uint32_t)n, nh = (uint32_t)(n >> 32), rl = (uint32_t)R, rh = (uint32_t)(R >> 32);
    uint64_t ll = (uint64_t)nl * rl, lh = (uint64_t)nl * rh, hl = (uint64_t)nh * rl, hh = (uint64_t)nh * rh;
    uint64_t mid = (ll >> 32) + (uint32_t)lh + (uint32_t)hl;
    uint64_t hi = hh + (lh >> 32) + (hl >> 32) + (mid >> 32), lo = (mid << 32) | (uint32_t)ll;
    return (hi << 2) | (lo >> 62);
}
/* N / A where R = (1<<62)/|A| was computed once for the triangle */
static inline int64_t gdiv(int64_t N, int64_t A, uint64_t R) {
    uint64_t n = N < 0 ? (uint64_t)-N : (uint64_t)N, d = A < 0 ? (uint64_t)-A : (uint64_t)A;
    if (n >= ((uint64_t)1 << 52)) return N / A;
    uint64_t q = mulhi62(n, R), rem = n - q * d;
    while (rem >= d) { q++; rem -= d; }
    return ((N < 0) != (A < 0)) ? -(int64_t)q : (int64_t)q;
}
/* (x << 16) / d for a positive 32-bit divisor, by 32-bit divisions */
static inline int64_t sdiv16(int64_t x, int d) {
    uint64_t n = (uint64_t)(x < 0 ? -x : x) << 16;
    if (d >= 65536 || (n >> 32) >= 0xffffffffu) return (x << 16) / d;
    uint32_t nh = (uint32_t)(n >> 32), nl = (uint32_t)n, ud = (uint32_t)d;
    uint32_t qh = nh / ud, r = nh % ud;
    uint32_t t = (r << 16) | (nl >> 16); uint32_t q1 = t / ud; r = t % ud;
    t = (r << 16) | (nl & 0xffff); uint32_t q2 = t / ud;
    uint64_t q = ((uint64_t)qh << 32) + ((uint64_t)q1 << 16) + q2;
    return x < 0 ? -(int64_t)q : (int64_t)q;
}
/* (wmin << 22) / w for 0 < wmin <= w < 2^30 (quotient <= 2^22): restoring long division */
static inline int64_t qdiv22(int32_t wmin, int32_t w) {
    uint32_t r = (uint32_t)wmin, d = (uint32_t)w, q = 0;
    if (r >= d) { q = 1; r -= d; }
    for (int i = 0; i < 22; i++) { r <<= 1; q <<= 1; if (r >= d) { r -= d; q |= 1; } }
    return q;
}
static void raster_body(const PV *p0, const PV *p1, const PV *p2);
static void raster_impl(const PV *p0, const PV *p1, const PV *p2) {
    const int ps = C_persp;
    if (m3g_skip_tiny) {   /* speed option: triangles smaller than m3g_skip_tiny pixels are dropped (2 * area in 1/256 px^2) */
        int64_t cr = (int64_t)(p1->sx - p0->sx) * (p2->sy - p0->sy) - (int64_t)(p2->sx - p0->sx) * (p1->sy - p0->sy);
        if (cr < 0) cr = -cr;
        if (cr < (int64_t)m3g_skip_tiny * 512) return;
    }
    if (ps) {
        if (m3g_affine >= 3) C_persp = 0;   /* speed option: never perspective correct */
        else {
            int sh = m3g_affine == 0 ? 10 : m3g_affine == 1 ? 4 : 2;   /* options 1/2: affine when w varies by less than 1/16 / 1/4 */
            int32_t mn = p0->w8, mx = mn; if (p1->w8 < mn) mn = p1->w8; if (p1->w8 > mx) mx = p1->w8; if (p2->w8 < mn) mn = p2->w8; if (p2->w8 > mx) mx = p2->w8;
            if (((int64_t)(mx - mn) << sh) <= mn) C_persp = 0;   /* parallel / near-constant w: affine is exact enough */
        }
    }
    raster_body(p0, p1, p2);
    C_persp = ps;
}
static void raster_body(const PV *p0, const PV *p1, const PV *p2) {
    rcp_prepare();
    int x0 = p0->sx, y0 = p0->sy, x1 = p1->sx, y1 = p1->sy, x2 = p2->sx, y2 = p2->sy;
    int64_t A = (int64_t)(x1 - x0) * (y2 - y0) - (int64_t)(x2 - x0) * (y1 - y0);
    if (A == 0) return;
    int front = C_wind == 0 ? (A < 0) : (A > 0);
    if (C_cull == 0 && !front) return;
    if (C_cull == 1 && front) return;
    /* sort by y */
    const PV *t[3] = { p0, p1, p2 };
    if (t[0]->sy > t[1]->sy) { const PV *s = t[0]; t[0] = t[1]; t[1] = s; }
    if (t[1]->sy > t[2]->sy) { const PV *s = t[1]; t[1] = t[2]; t[2] = s; }
    if (t[0]->sy > t[1]->sy) { const PV *s = t[0]; t[0] = t[1]; t[1] = s; }
    int ymin = t[0]->sy, ymid = t[1]->sy, ymax = t[2]->sy;
    int ra = (ymin - 8 + 15) >> 4, rb = (ymax - 8 + 15) >> 4;
    if (ra < C_cy0) ra = C_cy0;
    if (rb > C_cy1) rb = C_cy1;
    if (ra >= rb) return;
    /* edges: long (t0->t2), short upper (t0->t1), short lower (t1->t2) */
    int64_t slL = 0, slA = 0, slB = 0;
    int xt0 = t[0]->sx, xt1 = t[1]->sx, xt2 = t[2]->sx;
    if (ymax > ymin) slL = sdiv16(xt2 - xt0, ymax - ymin);
    if (ymid > ymin) slA = sdiv16(xt1 - xt0, ymid - ymin);
    if (ymax > ymid) slB = sdiv16(xt2 - xt1, ymax - ymid);
    /* a triangle that covers no pixel centre draws nothing: find out before the (expensive) gradient set-up */
    {
        int any = 0;
        for (int y = ra; y < rb; y++) {
            int yc = y * 16 + 8;
            int64_t xa = ((int64_t)xt0 << 16) + slL * (yc - ymin), xb;
            if (yc < ymid) xb = ((int64_t)xt0 << 16) + slA * (yc - ymin); else xb = ((int64_t)xt1 << 16) + slB * (yc - ymid);
            if (xa > xb) { int64_t s2 = xa; xa = xb; xb = s2; }
            int xs = (int)((xa - (8 << 16) + (1 << 20) - 1) >> 20), xe = (int)((xb - (8 << 16) + (1 << 20) - 1) >> 20);
            if (xs < C_cx0) xs = C_cx0;
            if (xe > C_cx1) xe = C_cx1;
            if (xs < xe) { any = 1; break; }
        }
        if (!any) return;
    }
    /* attribute gradients */
    const int tex = C_func >= 0;
    int64_t a0[10], a1[10], a2[10]; int na = 0;
    int ush = 0;
    #define SETA(f, sc) a0[na] = (int64_t)p0->f sc; a1[na] = (int64_t)p1->f sc; a2[na] = (int64_t)p2->f sc; na++;
    SETA(z, + 0) SETA(r, + 0) SETA(g, + 0) SETA(b, + 0) SETA(a, + 0)
    int iU = -1, iV = -1, iQ = -1;
    if (tex) {
        if (C_persp) {
            /* q = wmin/w * 2^22 per triangle; U = u*q, V = v*q */
            int32_t wmin = p0->w8; if (p1->w8 < wmin) wmin = p1->w8; if (p2->w8 < wmin) wmin = p2->w8;
            int64_t q0 = qdiv22(wmin, p0->w8), q1 = qdiv22(wmin, p1->w8), q2 = qdiv22(wmin, p2->w8);
            if (q0 < 1) q0 = 1; if (q1 < 1) q1 = 1; if (q2 < 1) q2 = 1;
            int64_t U0 = p0->u * q0, U1 = p1->u * q1, U2 = p2->u * q2, V0 = p0->v * q0, V1 = p1->v * q1, V2 = p2->v * q2;
            int64_t mx = 0; int64_t arr[6] = { U0, U1, U2, V0, V1, V2 };
            for (int i = 0; i < 6; i++) { int64_t m = arr[i] < 0 ? -arr[i] : arr[i]; if (m > mx) mx = m; }
            while ((mx >> ush) > 0x1fffffff) ush++;
            iU = na; a0[na] = U0 >> ush; a1[na] = U1 >> ush; a2[na] = U2 >> ush; na++;
            iV = na; a0[na] = V0 >> ush; a1[na] = V1 >> ush; a2[na] = V2 >> ush; na++;
            iQ = na; a0[na] = q0; a1[na] = q1; a2[na] = q2; na++;
        } else {
            iU = na; a0[na] = p0->u; a1[na] = p1->u; a2[na] = p2->u; na++;
            iV = na; a0[na] = p0->v; a1[na] = p1->v; a2[na] = p2->v; na++;
        }
    }
#ifdef M3G_STATS
    { char k[64]; int cc = (g_dummy_cc = 0); snprintf(k, 64, "tex=%d func=%d persp=%d zt=%d zw=%d blend=%d cull=%d athr=%d", tex, C_func, C_persp, C_ztest, C_zwrite, C_blend, C_cull, C_athr); stt_sel(k); stt[stt_cur].tris++; (void)cc; { int flat = p0->r==p1->r && p1->r==p2->r && p0->g==p1->g && p1->g==p2->g && p0->b==p1->b && p1->b==p2->b; int white = flat && (p0->r>>16)>=250 && (p0->g>>16)>=250 && (p0->b>>16)>=250; stt_flat += flat; stt_white += white; } }
#endif
    Grad g[10];
    {
        int white = p0->r >= (255 << 16) && p1->r >= (255 << 16) && p2->r >= (255 << 16) && p0->g >= (255 << 16) && p1->g >= (255 << 16) && p2->g >= (255 << 16)
                 && p0->b >= (255 << 16) && p1->b >= (255 << 16) && p2->b >= (255 << 16);
        int flat = p0->r == p1->r && p1->r == p2->r && p0->g == p1->g && p1->g == p2->g && p0->b == p1->b && p1->b == p2->b;
        C_fast = 0;
        if (C_mask) { }
        else if (tex && C_cwrite && C_blend == 64 && C_func == 228 && C_athr == 0 && ((!C_ztest && !C_zwrite) || C_depth)) { C_fast = 4; tx_prepare(); }
        else if (tex && C_cwrite && C_blend == 68 && C_athr == 0 && ((!C_ztest && !C_zwrite) || C_depth)) {
            if (C_func == 228 || (C_func == 227 && white)) C_fast = 1;
            else if (C_func == 227 && flat) { C_fast = 2; lut_prepare(p0->r >> 16, p0->g >> 16, p0->b >> 16); }
            else if (C_func == 227 && !C_wrapS && !C_wrapT) { C_fast = 3; tx_prepare(); }
        }
    }
    /* attributes the span loop never reads are not set up (saves 64-bit divisions per triangle) */
    const int needz = C_ztest || C_zwrite;
    const int needrgb = !(C_fast == 1 || C_fast == 2 || C_fast == 4);
    const int needa = !C_fast && !(C_blend == 68 && C_athr == 0);   /* fast modes never read alpha */
    const uint64_t Rcp = ((uint64_t)1 << 62) / (uint64_t)(A < 0 ? -A : A);
    for (int k = 0; k < na; k++) {
        if ((k == 0 && !needz) || (k >= 1 && k <= 3 && !needrgb) || (k == 4 && !needa)) { g[k].v0 = 0; g[k].dx = 0; g[k].dy = 0; continue; }
        int64_t d1 = a1[k] - a0[k], d2 = a2[k] - a0[k];
        int64_t nx = d1 * (y2 - y0) - d2 * (y1 - y0), ny = d2 * (x1 - x0) - d1 * (x2 - x0);
        g[k].v0 = a0[k]; g[k].dx = gdiv(nx * 16, A, Rcp); g[k].dy = gdiv(ny * 16, A, Rcp);
    }
    /* thin triangles (< ~3 px high measured across): the plane equation can overshoot at the span ends, so
       clamp every attribute to the range of its three vertex values (the true triangle never leaves that range) */
    int64_t amn[10], amx[10];
    int thin;
    {
        int bw = (x0 > x1 ? x0 : x1) > x2 ? (x0 > x1 ? x0 : x1) : x2; bw -= (x0 < x1 ? x0 : x1) < x2 ? (x0 < x1 ? x0 : x1) : x2;
        int bh = ymax - ymin; int L = bw > bh ? bw : bh;
        int64_t aa = A < 0 ? -A : A;
        thin = aa < (int64_t)48 * L;
        if (thin) for (int k = 0; k < na; k++) {
            int64_t lo = a0[k], hi = a0[k];
            if (a1[k] < lo) lo = a1[k]; if (a1[k] > hi) hi = a1[k]; if (a2[k] < lo) lo = a2[k]; if (a2[k] > hi) hi = a2[k];
            amn[k] = lo; amx[k] = hi;
        }
    }
    int act[10], nact = 0;
    for (int k = 0; k < na; k++) if (!((k == 0 && !needz) || (k >= 1 && k <= 3 && !needrgb) || (k == 4 && !needa))) act[nact++] = k;
#ifdef M3G_BENCH
    unsigned pf_t0 = NOW();
#endif
    for (int y = ra; y < rb; y++) {
        int yc = y * 16 + 8;
        int64_t xa = ((int64_t)xt0 << 16) + slL * (yc - ymin), xb;
        if (yc < ymid) xb = ((int64_t)xt0 << 16) + slA * (yc - ymin); else xb = ((int64_t)xt1 << 16) + slB * (yc - ymid);
        if (xa > xb) { int64_t s = xa; xa = xb; xb = s; }
        int xs = (int)((xa - (8 << 16) + (1 << 20) - 1) >> 20), xe = (int)((xb - (8 << 16) + (1 << 20) - 1) >> 20);
        if (xs < C_cx0) xs = C_cx0;
        if (xe > C_cx1) xe = C_cx1;
        if (xs >= xe) continue;
        int dx16 = xs * 16 + 8 - x0, dy16 = yc - y0;
        int64_t v[10], dxk[10];
        for (int k = 0; k < 5; k++) { v[k] = 0; dxk[k] = 0; }
        for (int j = 0; j < nact; j++) { int k = act[j]; v[k] = g[k].v0 + ((g[k].dx * dx16 + g[k].dy * dy16) >> 4); dxk[k] = g[k].dx; }
        if (thin) for (int j = 0; j < nact; j++) { int k = act[j];
            int64_t ve = v[k] + g[k].dx * (xe - 1 - xs);
            int64_t vs = v[k] < amn[k] ? amn[k] : v[k] > amx[k] ? amx[k] : v[k];
            ve = ve < amn[k] ? amn[k] : ve > amx[k] ? amx[k] : ve;
            v[k] = vs;
            if (xe - 1 > xs) { int64_t dd = ve - vs; int nn = xe - 1 - xs; dxk[k] = (dd >= -0x7fffffffLL && dd <= 0x7fffffffLL) ? (int64_t)((int32_t)dd / nn) : dd / nn; } else dxk[k] = 0;
        }
        int64_t U = 0, dU = 0, V = 0, dV = 0, Q = 0, dQ = 0;
        if (iU >= 0) { U = v[iU]; dU = dxk[iU]; V = v[iV]; dV = dxk[iV]; if (iQ >= 0) { Q = v[iQ]; dQ = dxk[iQ]; } }
        draw_span(y, xs, xe, (int)v[0], (int)dxk[0], (int)v[1], (int)dxk[1], (int)v[2], (int)dxk[2], (int)v[3], (int)dxk[3], (int)v[4], (int)dxk[4],
                  U, dU, V, dV, Q, dQ, ush);
    }
#ifdef M3G_BENCH
    { unsigned d = NOW() - pf_t0; if (C_fast) pf_rows_fast += d; else pf_rows_gen += d; }
#endif
}

static void raster(const PV *p0, const PV *p1, const PV *p2) {
#ifdef M3G_BENCH
    unsigned t = NOW(); raster_impl(p0, p1, p2); unsigned d = NOW() - t; pf_raster += d; pf_ntri++; if (C_fast) pf_ntri_fast++; if (pf_in_clip) pf_clip_raster += d;
#else
    raster_impl(p0, p1, p2);
#endif
}

/* ---------------- projection / clipping ---------------- */
static void project(const TV *t, PV *o) {
    int64_t w = t->w; if (w < 1) w = 1;
    int64_t nx, ny, nz;
    if (w <= (1LL << 30) && t->x > -w && t->x < w && t->y > -w && t->y < w && t->z > -w && t->z < w) {
        int64_t r = ((int64_t)1 << 62) / w;
        nx = (t->x * r) >> 46; ny = (t->y * r) >> 46; nz = (t->z * r) >> 46;
    } else {
        double iw = 65536.0 / (double)w;
        double dx = (double)t->x * iw, dy = (double)t->y * iw, dz = (double)t->z * iw;
        nx = dx < -65536.0 ? -65536 : dx > 65536.0 ? 65536 : (int64_t)dx;
        ny = dy < -65536.0 ? -65536 : dy > 65536.0 ? 65536 : (int64_t)dy;
        nz = dz < -65536.0 ? -65536 : dz > 65536.0 ? 65536 : (int64_t)dz;
    }
    if (nx < -65536) nx = -65536; if (nx > 65536) nx = 65536;
    if (ny < -65536) ny = -65536; if (ny > 65536) ny = 65536;
    if (nz < -65536) nz = -65536; if (nz > 65536) nz = 65536;
    o->sx = C_vx * 16 + (int)(((nx + 65536) * C_vw) >> 13);
    o->sy = C_vy * 16 + (int)(((65536 - ny) * C_vh) >> 13);
    int zs = (int)((nz + 65536) >> 1); if (zs > 65535) zs = 65535;
    int z = C_dn + (int)(((int64_t)zs * (C_df - C_dn)) >> 16);
    o->z = z << 8;
    int64_t w8 = C_wshift >= 0 ? (w >> C_wshift) : (w << -C_wshift);
    if (w8 < 1) w8 = 1; if (w8 > 0x3fffffff) w8 = 0x3fffffff;
    o->w8 = (int32_t)w8;
    o->u = t->u; o->v = t->v; o->r = t->r << 16; o->g = t->g << 16; o->b = t->b << 16; o->a = t->a << 16;
}

static inline int64_t lerp64(int64_t a, int64_t b, int64_t t) { return a + (((b - a) * t) >> 16); }
static inline int32_t lerp32(int32_t a, int32_t b, int64_t t) { return (int32_t)(a + (((int64_t)(b - a) * t) >> 16)); }

static int clip_plane(const TV *in, int n, TV *out, int plane) {
    int m = 0;
    for (int i = 0; i < n; i++) {
        const TV *a = &in[i], *b = &in[i + 1 == n ? 0 : i + 1];
        int64_t da, db;
        switch (plane) {
        case 0: da = a->w + a->x; db = b->w + b->x; break; case 1: da = a->w - a->x; db = b->w - b->x; break;
        case 2: da = a->w + a->y; db = b->w + b->y; break; case 3: da = a->w - a->y; db = b->w - b->y; break;
        case 4: da = a->w + a->z; db = b->w + b->z; break; default: da = a->w - a->z; db = b->w - b->z; break;
        }
        if (da >= 0) out[m++] = *a;
        if ((da >= 0) != (db >= 0)) {
            int64_t sa = da, sb = db;
            while (sa > (1LL << 45) || sa < -(1LL << 45) || sb > (1LL << 45) || sb < -(1LL << 45)) { sa >>= 1; sb >>= 1; }
            int64_t den = sa - sb;
            int64_t t = den ? (sa << 16) / den : 0;
            if (t < 0) t = 0; else if (t > 65536) t = 65536;
            TV *o = &out[m++];
            o->x = lerp64(a->x, b->x, t); o->y = lerp64(a->y, b->y, t); o->z = lerp64(a->z, b->z, t); o->w = lerp64(a->w, b->w, t);
            o->u = lerp32(a->u, b->u, t); o->v = lerp32(a->v, b->v, t); o->r = lerp32(a->r, b->r, t); o->g = lerp32(a->g, b->g, t);
            o->b = lerp32(a->b, b->b, t); o->a = lerp32(a->a, b->a, t); o->oc = 0;
        }
    }
    return m;
}

static void tri_clipped_impl(const TV *a, const TV *b, const TV *c);
static void tri_clipped(const TV *a, const TV *b, const TV *c) {
#ifdef M3G_BENCH
    unsigned t = NOW(); pf_in_clip = 1; tri_clipped_impl(a, b, c); pf_in_clip = 0; pf_clip += NOW() - t; pf_nclip++;
#else
    tri_clipped_impl(a, b, c);
#endif
}
static void tri_clipped_impl(const TV *a, const TV *b, const TV *c) {
    TV buf1[12], buf2[12]; TV *in = buf1, *out = buf2; int n = 3;
    buf1[0] = *a; buf1[1] = *b; buf1[2] = *c;
    for (int p = 0; p < 6 && n >= 3; p++) { n = clip_plane(in, n, out, p); TV *s = in; in = out; out = s; }
    if (n < 3) return;
    PV pv[12];
    for (int i = 0; i < n; i++) project(&in[i], &pv[i]);
    for (int i = 1; i + 1 < n; i++) raster(&pv[0], &pv[i], &pv[i + 1]);
}

/* ---------------- render(pix, depth, cfg, fl, ps, pb, col, ts, tb, tex, texA, idx, strips) ---------------- */
static TV *g_tv; static PV *g_pv; static uint8_t *g_pvok; static int g_cap;

static ref_t g_jh; static int g_jh_on;
static void n3_render_body(slot_t *a);
static void n3_render_impl(slot_t *a) {
    n3_render_body(a);
    if (g_jh_on) { root_pop(1); g_jh_on = 0; g_jh = 0; g_tv = NULL; g_pv = NULL; g_pvok = NULL; g_cap = 0; }
}
static void n3_render_body(slot_t *a) {
    cap_render(a);
#ifdef M3G_BENCH
    unsigned pf_a = NOW();
#endif
    if (!a[0] || !a[2] || !a[3] || !a[11] || !a[12] || (!a[4] && !a[5])) { vm_throw("java/lang/NullPointerException", NULL); return; }
    if (ALEN(a[2]) < 36 || ALEN(a[3]) < 45) return;
    int32_t *cfg = ARR32(a[2]); int32_t *fl = ARR32(a[3]);
    C_pix = ARR16(a[0]); C_depth = a[1] ? (uint16_t *)ARR16(a[1]) : NULL;
    C_stride = cfg[0]; C_cx0 = cfg[1]; C_cy0 = cfg[2]; C_cx1 = cfg[3]; C_cy1 = cfg[4]; C_vx = cfg[5]; C_vy = cfg[6]; C_vw = cfg[7]; C_vh = cfg[8];
    if (C_stride <= 0 || C_cx0 < 0 || C_cy0 < 0 || C_cx1 > C_stride) return;
    if (C_cy1 > 0 && (int64_t)C_cy1 * C_stride > ALEN(a[0])) return;
    if (C_depth && C_cy1 > 0 && (int64_t)C_cy1 * C_stride > ALEN(a[1])) return;
    if (lr_on) {   /* low-resolution option: same call, drawn into the scratch buffer with everything divided by N */
        int D = m3g_res_div; lr_ensure(1);
        C_pix = lr_pix; C_depth = a[1] ? lr_dep : NULL; C_stride = lr_sw;
        C_cx0 = cfg[1] / D; C_cy0 = cfg[2] / D; C_cx1 = (cfg[3] + D - 1) / D; C_cy1 = (cfg[4] + D - 1) / D;
        C_vx = cfg[5] >= 0 ? cfg[5] / D : -((-cfg[5] + D - 1) / D); C_vy = cfg[6] >= 0 ? cfg[6] / D : -((-cfg[6] + D - 1) / D);
        C_vw = (cfg[7] + D / 2) / D; if (C_vw < 1) C_vw = 1; C_vh = (cfg[8] + D / 2) / D; if (C_vh < 1) C_vh = 1;
    }
    int nv = cfg[9], npc = cfg[10], ncc = cfg[11], ntc = cfg[12];
    C_blend = cfg[13]; C_athr = cfg[14]; C_ztest = cfg[15]; C_zwrite = cfg[16]; C_cwrite = cfg[17]; C_cull = cfg[18]; C_wind = cfg[19]; C_persp = cfg[20];
    C_func = cfg[21]; C_tw = cfg[22]; C_th = cfg[23]; C_wrapS = cfg[24]; C_wrapT = cfg[25]; int defc = cfg[26]; C_dn = cfg[27]; C_df = cfg[28]; C_bcol = cfg[29];
    int tt = cfg[30];
    if (nv <= 0 || nv > 65535 || npc < 3) return;
    const int16_t *ps = a[4] ? (const int16_t *)ARR16(a[4]) : NULL; const int8_t *pb = a[5] ? (const int8_t *)ARR8(a[5]) : NULL;
    const uint8_t *col = a[6] ? ARR8(a[6]) : NULL;
    const int16_t *ts = a[7] ? (const int16_t *)ARR16(a[7]) : NULL; const int8_t *tb = a[8] ? (const int8_t *)ARR8(a[8]) : NULL;
    if ((int64_t)nv * npc > ALEN(ps ? a[4] : a[5])) return;
    if (col && (ncc < 3 || (int64_t)nv * ncc > ALEN(a[6]))) col = NULL;
    if (C_func >= 0 && (!a[9] || (!ts && !tb) || ntc < 2 || (int64_t)nv * ntc > ALEN(ts ? a[7] : a[8]))) C_func = -1;
    if (C_func >= 0) {
        C_tex = ARR16(a[9]); C_texA = a[10] ? ARR8(a[10]) : NULL;
        int64_t tsz = (int64_t)C_tw * C_th;
        if (C_tw <= 0 || C_th <= 0 || (C_tw & (C_tw - 1)) || (C_th & (C_th - 1)) || tsz > ALEN(a[9]) || (C_texA && tsz > ALEN(a[10]))) { C_func = -1; }
        else { C_wm = C_tw - 1; C_hm = C_th - 1; C_wsh = 0; while ((1 << C_wsh) < C_tw) C_wsh++; }
    }
    /* second texture unit = alpha mask (unit 0 ALPHA image over a colour texture on unit 1): the mask bytes follow the colour alpha in a[10];
       mask texel = colour texel position * (kx,ky) (Q16) */
    C_mask = NULL;
    if (C_func >= 0 && cfg[31] > 0 && cfg[32] > 0 && C_texA && ALEN(a[10]) >= C_tw * C_th + cfg[31] * cfg[32] && !(cfg[31] & (cfg[31] - 1)) && !(cfg[32] & (cfg[32] - 1))) {
        C_mw = cfg[31]; C_mh = cfg[32]; C_mkx = cfg[33]; C_mky = cfg[34]; C_mws = cfg[35] & 1; C_mwt = (cfg[35] >> 1) & 1; C_mask = C_texA + C_tw * C_th;
    }
    /* depth range sanity */
    if (C_dn < 0) C_dn = 0; if (C_df > 65535) C_df = 65535;
    /* MVP = PV * model * (bias,scale) */
    float M[16], PVm[16], Mo[16], F[16], S[16];
    for (int i = 0; i < 16; i++) { PVm[i] = b2f(fl[i]); Mo[i] = b2f(fl[16 + i]); }
    float sc = b2f(fl[32]);
    for (int i = 0; i < 16; i++) S[i] = 0;
    S[0] = S[5] = S[10] = sc; S[15] = 1.0f; S[3] = b2f(fl[33]); S[7] = b2f(fl[34]); S[11] = b2f(fl[35]);
    mmul(F, PVm, Mo); mmul(M, F, S);
    /* fixed-point matrix */
    uint32_t mxb = 0;
    for (int i = 0; i < 16; i++) { uint32_t b = f2b(M[i]) & 0x7fffffff; if (b > mxb) mxb = b; }
    if (mxb == 0) return;
    int e = (int)(mxb >> 23) - 127;
    int cs = 29 - e;          /* max coefficient ~ 2^29 */
    int32_t mf[16]; for (int i = 0; i < 16; i++) mf[i] = f2fix(M[i], cs, e);
    C_wshift = cs - 8;
    /* texture coordinate parameters */
    int64_t tsc = 0, tbu = 0, tbv = 0; int64_t m0 = 0, m1 = 0, m3 = 0, m4 = 0, m5 = 0, m7 = 0;
    if (C_func >= 0) {
        tsc = f2q(b2f(fl[36]), 24); tbu = f2q(b2f(fl[37]), 24); tbv = f2q(b2f(fl[38]), 24);
        if (tt) { m0 = f2q(b2f(fl[39]), 16); m1 = f2q(b2f(fl[40]), 16); m3 = f2q(b2f(fl[41]), 24); m4 = f2q(b2f(fl[42]), 16); m5 = f2q(b2f(fl[43]), 16); m7 = f2q(b2f(fl[44]), 24); }
    }
    if (nv > g_cap) {
        size_t need = (size_t)nv * (sizeof(TV) + sizeof(PV) + 1) + 64;
        free(g_tv); free(g_pv); free(g_pvok); g_tv = NULL; g_pv = NULL; g_pvok = NULL; g_cap = 0;
        if (plat_can_alloc(need)) {
            uint8_t *blk = malloc(need);
            if (blk) {
                uint8_t *q = (uint8_t *)(((uintptr_t)blk + 7) & ~(uintptr_t)7);
                g_tv = (TV *)blk;
                /* keep blk at g_tv so free(g_tv) releases the single block */
                if (q != blk) { free(blk); g_tv = NULL; }
                else { g_pv = (PV *)(q + sizeof(TV) * nv); g_pvok = q + (sizeof(TV) + sizeof(PV)) * nv; g_cap = nv; }
            }
        } else {
            /* little C heap left: borrow the scratch from the Java heap for this call only */
            g_jh = heap_alloc(class_array_by_name("[B"), (int)need);
            if (g_jh) {
                root_push(&g_jh); g_jh_on = 1;
                uint8_t *q = (uint8_t *)(((uintptr_t)ARR8(g_jh) + 7) & ~(uintptr_t)7);
                g_tv = (TV *)q; q += sizeof(TV) * nv; g_pv = (PV *)q; q += sizeof(PV) * nv; g_pvok = q; g_cap = nv;
            }
        }
        if (!g_cap) { free(g_tv); free(g_pv); free(g_pvok); g_tv = NULL; g_pv = NULL; g_pvok = NULL; vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    }
#ifdef M3G_BENCH
    unsigned pf_b = NOW(); pf_pre += pf_b - pf_a; pf_nvtx += nv;
#endif
    int dr = (defc >> 16) & 255, dg = (defc >> 8) & 255, db = defc & 255, da = (defc >> 24) & 255;
    for (int i = 0; i < nv; i++) {
        int x, y, z;
        if (ps) { x = ps[i * npc]; y = ps[i * npc + 1]; z = ps[i * npc + 2]; } else { x = pb[i * npc]; y = pb[i * npc + 1]; z = pb[i * npc + 2]; }
        TV *t = &g_tv[i];
        t->x = (int64_t)mf[0] * x + (int64_t)mf[1] * y + (int64_t)mf[2] * z + mf[3];
        t->y = (int64_t)mf[4] * x + (int64_t)mf[5] * y + (int64_t)mf[6] * z + mf[7];
        t->z = (int64_t)mf[8] * x + (int64_t)mf[9] * y + (int64_t)mf[10] * z + mf[11];
        t->w = (int64_t)mf[12] * x + (int64_t)mf[13] * y + (int64_t)mf[14] * z + mf[15];
        int64_t w = t->w; uint8_t oc = 0;
        /* plain homogeneous plane tests (valid for any sign of w; a vertex behind the camera is outside near/far) */
        if (t->x < -w) oc |= 1; if (t->x > w) oc |= 2; if (t->y < -w) oc |= 4; if (t->y > w) oc |= 8; if (t->z < -w) oc |= 16; if (t->z > w) oc |= 32;
        t->oc = oc;
        if (col) {
            t->r = col[i * ncc]; t->g = col[i * ncc + 1]; t->b = col[i * ncc + 2]; t->a = ncc > 3 ? col[i * ncc + 3] : 255;
        } else { t->r = dr; t->g = dg; t->b = db; t->a = da; }
        if (C_func >= 0) {
            int tu, tv2; if (ts) { tu = ts[i * ntc]; tv2 = ts[i * ntc + 1]; } else { tu = tb[i * ntc]; tv2 = tb[i * ntc + 1]; }
            int64_t uq = tu * tsc + tbu, vq = tv2 * tsc + tbv;       /* Q24 */
            if (tt) { int64_t nu = ((m0 * (uq >> 8)) >> 8) + ((m1 * (vq >> 8)) >> 8) + m3, nvv = ((m4 * (uq >> 8)) >> 8) + ((m5 * (vq >> 8)) >> 8) + m7; uq = nu; vq = nvv; }
            t->u = (int32_t)((uq * C_tw) >> 16); t->v = (int32_t)((vq * C_th) >> 16);
        } else { t->u = t->v = 0; }
    }
#ifdef M3G_STATS
    { extern unsigned long st_nv_sum, st_ni_sum, st_calls_h; st_nv_sum += nv; st_ni_sum += ALEN(a[11]); st_calls_h++; }
#endif
#ifdef M3G_BENCH
    unsigned pf_c = NOW(); pf_vtx += pf_c - pf_b;
#endif
    memset(g_pvok, 0, nv);
    const int32_t *idx = ARR32(a[11]); const int32_t *len = ARR32(a[12]); int ns = ALEN(a[12]), ni = ALEN(a[11]);
    int p = 0;
    for (int s = 0; s < ns; s++) {
        int l = len[s]; if (l < 0 || l > ni - p) break;
        for (int k = 0; k + 2 < l; k++) {
            int i0 = idx[p + k], i1 = idx[p + k + 1], i2 = idx[p + k + 2];
            if (k & 1) { int tmp = i0; i0 = i1; i1 = tmp; }
            if ((unsigned)i0 >= (unsigned)nv || (unsigned)i1 >= (unsigned)nv || (unsigned)i2 >= (unsigned)nv) continue;
            TV *A = &g_tv[i0], *B = &g_tv[i1], *C = &g_tv[i2];
            if (A->oc & B->oc & C->oc) continue;
            if ((A->oc | B->oc | C->oc) == 0) {
                int ii[3] = { i0, i1, i2 };
                for (int q = 0; q < 3; q++) if (!g_pvok[ii[q]]) { project(&g_tv[ii[q]], &g_pv[ii[q]]); g_pvok[ii[q]] = 1; }
                raster(&g_pv[i0], &g_pv[i1], &g_pv[i2]);
            } else tri_clipped(A, B, C);
        }
        p += l;
    }
#ifdef M3G_BENCH
    pf_tri_loop += NOW() - pf_c;
#endif
}

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
extern uint64_t plat_time_ms(void);
/* per-configuration cost table: where does the rasterizer time go in the real game? (printed by m3g_report) */
static struct { unsigned key, calls, ms, px, spans; } pcf[24]; static int npcf;
static void n3_render(slot_t *a) {
    uint64_t t0 = plat_time_ms(); unsigned px0 = st_px, sp0 = st_spans;
    n3_render_impl(a);
    unsigned dt = (unsigned)(plat_time_ms() - t0); st_ms += dt; pf_n3_ms = st_ms; st_calls++;
    unsigned key = (unsigned)C_fast | (unsigned)(C_ztest != 0) << 3 | (unsigned)(C_zwrite != 0) << 4 | (unsigned)(C_blend & 7) << 5 | (unsigned)(C_func & 7) << 8
                 | (unsigned)(C_wrapS != 0) << 11 | (unsigned)(C_tex != NULL && C_tw >= 128) << 12 | (unsigned)(C_texA != NULL) << 13 | (unsigned)(C_persp != 0) << 14;
    int i; for (i = 0; i < npcf && pcf[i].key != key; i++);
    if (i == npcf) { if (npcf == 24) i = 23; else { pcf[npcf].key = key; i = npcf++; } }
    pcf[i].calls++; pcf[i].ms += dt; pcf[i].px += st_px - px0; pcf[i].spans += st_spans - sp0;
}
#ifndef WITH_BENCH
#define WITH_BENCH 0
#endif
#if WITH_BENCH
static volatile uint32_t bsink;
static void bench_core(void) {
    uint64_t t0; unsigned ms;
    /* A: pure ALU loop, 20M iterations */
    t0 = plat_time_ms(); { uint32_t a = 1; for (int i = 0; i < 20000000; i++) a = a * 3 + (a >> 3) + i; bsink = a; } ms = (unsigned)(plat_time_ms() - t0);
    printf("[bench] ALU 20M iters: %u ms\n", ms);
    /* B: uint32 divisions */
    t0 = plat_time_ms(); { uint32_t a = 0; for (uint32_t i = 1; i < 200001; i++) a += 0xffffffffu / i; bsink = a; } ms = (unsigned)(plat_time_ms() - t0);
    printf("[bench] 200k uint32 div: %u ms\n", ms);
    /* C: int64 divisions */
    t0 = plat_time_ms(); { int64_t a = 0; for (int64_t i = 1; i < 50001; i++) a += ((int64_t)i * 123456789123LL) / (i + 77); bsink = (uint32_t)a; } ms = (unsigned)(plat_time_ms() - t0);
    printf("[bench] 50k int64 div: %u ms\n", ms);
    /* D/E: memory (malloc heap): sequential 16-bit copy 64KB, x32 = 1M halfwords */
    uint16_t *src = malloc(131072), *dst = malloc(131072);
    if (src && dst) {
        for (int i = 0; i < 65536; i++) src[i] = (uint16_t)i;
        t0 = plat_time_ms(); for (int r = 0; r < 32; r++) for (int i = 0; i < 32768; i++) dst[i] = src[i]; ms = (unsigned)(plat_time_ms() - t0);
        printf("[bench] seq 16-bit copy 1M halfwords (64KB): %u ms\n", ms);
        /* 128KB texture, texture-like 2D walk, 1M reads + writes into a 64KB row-ish buffer */
        t0 = plat_time_ms(); { uint32_t tu = 0, tv = 0; for (int i = 0; i < 1048576; i++) { dst[i & 32767] = src[(((tv >> 16) & 255) << 8) + ((tu >> 16) & 255)]; tu += 0x9000; tv += 0x5000; } } ms = (unsigned)(plat_time_ms() - t0);
        printf("[bench] texture walk 1M px (128KB tex): %u ms\n", ms);
        t0 = plat_time_ms(); for (int r = 0; r < 100; r++) memset(dst, r, 65536); ms = (unsigned)(plat_time_ms() - t0);
        printf("[bench] memset 6.5MB: %u ms\n", ms);
    }
    free(src); free(dst);
    /* F: the real rasteriser on synthetic geometry: long spans vs short spans, big vs small texture, shaded vs white */
    {
        px_t *fb = malloc(240 * 320 * 2); px_t *tex = malloc(256 * 256 * 2);
        if (fb && tex) {
            for (int i = 0; i < 256 * 256; i++) tex[i] = (px_t)(i * 2654435761u >> 16);
            C_pix = fb; C_depth = NULL; C_stride = 240; C_cx0 = 0; C_cy0 = 0; C_cx1 = 240; C_cy1 = 320;
            C_cull = 2; C_wind = 0; C_blend = 68; C_athr = 0; C_ztest = 0; C_zwrite = 0; C_cwrite = 1; C_persp = 1; C_func = 227;
            C_tex = tex; C_texA = NULL; C_wrapS = C_wrapT = 0; C_dn = 0; C_df = 65535; C_wshift = 0; C_bcol = 0;
            static const int tsz[2] = { 256, 32 }; static const int col[2] = { 200, 255 }; static const int qw[2] = { 240, 40 };
            for (int ts = 0; ts < 2; ts++) for (int c = 0; c < 2; c++) for (int q = 0; q < 2; q++) {
                int T = tsz[ts]; C_tw = C_th = T; C_wm = C_hm = T - 1; C_wsh = 0; while ((1 << C_wsh) < T) C_wsh++;
                unsigned npx = 0; t0 = plat_time_ms();
                for (int pass = 0; pass < 12; pass++) for (int x0 = 0; x0 < 240; x0 += qw[q]) {
                    PV a, b, cc, d; int xa = x0 * 16, xb = (x0 + qw[q]) * 16, ya = 0, yb = 300 * 16;
                    PV *v[4] = { &a, &b, &cc, &d }; int xs4[4] = { xa, xb, xb, xa }, ys4[4] = { ya, ya, yb, yb };
                    for (int k = 0; k < 4; k++) {
                        v[k]->sx = xs4[k]; v[k]->sy = ys4[k]; v[k]->z = 0; v[k]->w8 = 1000 + (ys4[k] >> 4) * 3;
                        v[k]->u = (xs4[k] >> 4) * 300 + pass * 77; v[k]->v = (ys4[k] >> 4) * 200;
                        v[k]->r = (col[c] - (k & 1) * (c ? 0 : 60)) << 16; v[k]->g = col[c] << 16; v[k]->b = col[c] << 16; v[k]->a = 255 << 16;
                    }
                    raster(&a, &b, &cc); raster(&a, &cc, &d);
                    npx += qw[q] * 300;
                }
                ms = (unsigned)(plat_time_ms() - t0);
                printf("[bench] raster tex %dx%d %s spans~%dpx: %u px in %u ms = %u ns/px\n", T, T, c ? "white" : "shaded", qw[q] / 2, npx, ms, (unsigned)((uint64_t)ms * 1000000ull / npx));
            }
        }
        free(fb); free(tex);
    }
    /* G: the paths Deep 3D uses: 128x128 texture, long spans, depth buffer, per-config ns/px */
    {
        px_t *fb = malloc(240 * 320 * 2); px_t *tex = malloc(128 * 128 * 2); uint16_t *db = malloc(240 * 320 * 2); uint8_t *ta = malloc(128 * 128);
        if (fb && tex && db && ta) {
            for (int i = 0; i < 128 * 128; i++) { tex[i] = (px_t)(i * 2654435761u >> 16); ta[i] = (i % 7 == 0) ? 128 : 255; }
            static const struct { const char *nm; int func, blend, zt, zw, wrap, alpha, shaded; } cf[] = {
                { "REPLACE nodepth",           228, 68, 0, 0, 0, 0, 0 },
                { "REPLACE depth t+w repeat",  228, 68, 1, 1, 0, 0, 0 },
                { "MODULATE shaded depth t+w", 227, 68, 1, 1, 0, 0, 1 },
                { "sky ALPHA clamp depth t",   228, 64, 1, 0, 1, 1, 0 },
                { "sky ALPHA clamp no alpha",  228, 64, 1, 0, 1, 0, 0 },
                { "REPLACE depth t only",      228, 68, 1, 0, 0, 0, 0 },
            };
            for (unsigned k = 0; k < sizeof cf / sizeof cf[0]; k++) {
                for (int i = 0; i < 240 * 320; i++) db[i] = 0xffff;
                C_pix = fb; C_depth = db; C_stride = 240; C_cx0 = 0; C_cy0 = 0; C_cx1 = 240; C_cy1 = 320;
                C_cull = 2; C_wind = 0; C_blend = cf[k].blend; C_athr = 0; C_ztest = cf[k].zt; C_zwrite = cf[k].zw; C_cwrite = 1; C_persp = 1; C_func = cf[k].func;
                C_tex = tex; C_texA = cf[k].alpha ? ta : NULL; C_wrapS = C_wrapT = cf[k].wrap; C_dn = 0; C_df = 65535; C_wshift = 0; C_bcol = 0;
                C_tw = C_th = 128; C_wm = C_hm = 127; C_wsh = 7;
                unsigned npx = 0; uint64_t t0 = plat_time_ms();
                for (int pass = 0; pass < 12; pass++) {
                    PV a, b, cc, d; int xa = 0, xb = 240 * 16, ya = 0, yb = 300 * 16;
                    PV *v[4] = { &a, &b, &cc, &d }; int xs4[4] = { xa, xb, xb, xa }, ys4[4] = { ya, ya, yb, yb };
                    for (int j = 0; j < 4; j++) {
                        v[j]->sx = xs4[j]; v[j]->sy = ys4[j]; v[j]->z = 0; v[j]->w8 = 1000 + (ys4[j] >> 4) * 3;
                        v[j]->u = ((xs4[j] >> 4) * 100 + pass * 77) % (cf[k].wrap ? 126 * 256 : 100000000); v[j]->v = (ys4[j] >> 4) * (cf[k].wrap ? 0 : 100);
                        if (cf[k].wrap) { v[j]->u = (xs4[j] >> 4) * 100 % (126 * 256); v[j]->v = (ys4[j] >> 4) * 100 % (126 * 256); }
                        v[j]->r = (cf[k].shaded ? 200 - (j & 1) * 60 : 255) << 16; v[j]->g = (cf[k].shaded ? 200 : 255) << 16; v[j]->b = v[j]->g; v[j]->a = 255 << 16;
                    }
                    raster(&a, &b, &cc); raster(&a, &cc, &d);
                    npx += 240 * 300;
                }
                unsigned ms = (unsigned)(plat_time_ms() - t0);
                printf("[bench] G %-28s %u px in %u ms = %u ns/px\n", cf[k].nm, npx, ms, (unsigned)((uint64_t)ms * 1000000ull / npx));
            }
        }
        free(fb); free(tex); free(db); free(ta);
    }
}

static unsigned mbps10(uint64_t bytes, unsigned ms) { return ms ? (unsigned)(bytes * 10000ull / ((uint64_t)ms * 1048576ull)) : 0; }
static void mem_test(size_t S) {
    uint32_t *a = malloc(S), *b = malloc(S); unsigned reps = (unsigned)((8u << 20) / S), ms; uint64_t t0; size_t n = S / 4;
    if (!a || !b) { free(a); free(b); return; }
    for (size_t i = 0; i < n; i++) a[i] = (uint32_t)i * 2654435761u;
    t0 = plat_time_ms(); { uint32_t sum = 0; for (unsigned r = 0; r < reps; r++) for (size_t i = 0; i < n; i += 4) sum += a[i] + a[i + 1] + a[i + 2] + a[i + 3]; bsink = sum; } ms = (unsigned)(plat_time_ms() - t0);
    unsigned rd = mbps10((uint64_t)S * reps, ms);
    t0 = plat_time_ms(); for (unsigned r = 0; r < reps; r++) for (size_t i = 0; i < n; i += 4) { a[i] = r; a[i + 1] = r; a[i + 2] = r; a[i + 3] = r; } ms = (unsigned)(plat_time_ms() - t0);
    unsigned wr = mbps10((uint64_t)S * reps, ms);
    t0 = plat_time_ms(); for (unsigned r = 0; r < reps; r++) memcpy(b, a, S); ms = (unsigned)(plat_time_ms() - t0);
    unsigned cp = mbps10((uint64_t)S * reps, ms);
    printf("[bench] memory %7u bytes: read %u.%u MB/s, write %u.%u MB/s, memcpy %u.%u MB/s (copied)\n", (unsigned)S, rd / 10, rd % 10, wr / 10, wr % 10, cp / 10, cp % 10);
    free(a); free(b);
}
#define BNC_FILE "fpjvm.bnc"
static void swap_test(int kb) {
    static const int chunk = 32768; uint8_t *buf = malloc(chunk);
    if (!buf) return;
    printf("[bench] swap-file test up to %d KB (file %s)\n", kb, BNC_FILE);
    int sizes[12], ns = 0; for (int s = 128; s < kb && ns < 11; s *= 4) sizes[ns++] = s; sizes[ns++] = kb;
    for (int k = 0; k < ns; k++) {
        int sz = sizes[k]; uint64_t t0; unsigned wms, rms, rrms; int bad = 0;
        FILE *f = fopen(BNC_FILE, "wb"); if (!f) { printf("[bench] cannot create %s\n", BNC_FILE); break; }
        for (int i = 0; i < chunk; i++) buf[i] = (uint8_t)(i * 7 + 3);
        t0 = plat_time_ms();
        for (int done = 0; done < sz * 1024; done += chunk) { int n = sz * 1024 - done < chunk ? sz * 1024 - done : chunk; if (fwrite(buf, 1, n, f) != (size_t)n) { bad = 1; printf("[bench] write failed at %d bytes\n", done); break; } }
        if (fflush(f)) { bad = 1; printf("[bench] fflush failed\n"); }
        fclose(f); f = NULL; wms = (unsigned)(plat_time_ms() - t0);
        f = fopen(BNC_FILE, "rb"); if (!f) { bad = 1; printf("[bench] cannot reopen for reading\n"); break; }
        t0 = plat_time_ms();
        for (int done = 0; done < sz * 1024 && !bad; done += chunk) { int n = sz * 1024 - done < chunk ? sz * 1024 - done : chunk; { size_t rn = fread(buf, 1, n, f); if (rn != (size_t)n) { bad = 1; printf("[bench] read failed at %d bytes: got %u of %d\n", done, (unsigned)rn, n); break; } if (buf[5] != (uint8_t)(5 * 7 + 3)) { bad = 1; printf("[bench] read data mismatch at %d\n", done); break; } } }
        rms = (unsigned)(plat_time_ms() - t0);
        t0 = plat_time_ms(); { unsigned seed = 12345; int nr = 128; for (int i = 0; i < nr && !bad; i++) { seed = seed * 1103515245u + 12345u; long off = (long)((seed >> 8) % (unsigned)(sz * 1024 - 4096)) & ~4095L; if (fseek(f, off, SEEK_SET)) { bad = 1; printf("[bench] random fseek(%ld) failed\n", off); } else if (fread(buf, 1, 4096, f) != 4096) { bad = 1; printf("[bench] random read failed at %ld\n", off); } } } rrms = (unsigned)(plat_time_ms() - t0);
        if (f) fclose(f);
        if (bad) { printf("[bench] swap %6d KB: I/O ERROR\n", sz); break; }
        printf("[bench] swap %6d KB: write %u ms (%u KB/s), read %u ms (%u KB/s), random 4KB read x128 %u ms (%u reads/s)\n", sz, wms, wms ? (unsigned)((uint64_t)sz * 1000 / wms) : 0, rms, rms ? (unsigned)((uint64_t)sz * 1000 / rms) : 0, rrms, rrms ? 128000u / rrms : 0);
    }
    { FILE *tf = fopen(BNC_FILE, "wb"); if (tf) fclose(tf); }   /* no delete in this libc: truncate to 0 bytes */
    free(buf);
}
void fp_bench(int swap_kb) {
    printf("[bench] ---- fpjvm benchmark ----\n");
    bench_core();
    mem_test(8192); mem_test(65536); mem_test(1048576);
    if (swap_kb >= 64) swap_test(swap_kb);
    printf("[bench] ---- done ----\n");
}
#endif /* WITH_BENCH */
extern unsigned pf_yh_n[34], pf_yh_ms[34], pf_idle_tid_ms[16], pf_sl_n[16], pf_sl_ms[16];
unsigned pf_idle_ms, pf_idle_n, pf_gc_ms, pf_gc_n, pf_pres_ms, pf_pres_n;
void m3g_report(void) {
#ifdef M3G_BENCH
    printf("[perf] idle/sleep waits: %u times, %u ms total\n", pf_idle_n, pf_idle_ms);
    for (int i = 0; i < 34; i++) if (pf_yh_n[i] > 20) printf("[perf]   wait(%d%s ms requested): %u times, %u ms actual\n", i, i == 33 ? "+" : "", pf_yh_n[i], pf_yh_ms[i]);
    for (int i = 0; i < 16; i++) if (pf_sl_n[i] || pf_idle_tid_ms[i]) printf("[perf]   thread slot %d: %u Thread.sleep calls (%u ms requested total); idle waits caused by it: %u ms\n", i, pf_sl_n[i], pf_sl_ms[i], pf_idle_tid_ms[i]);
    printf("[perf] GC: %u runs, %u ms total; present (copy+LCD flip wait): %u frames, %u ms total\n", pf_gc_n, pf_gc_ms, pf_pres_n, pf_pres_ms);
    printf("[perf] pre(matrix etc) %u ms, vertices %u ms (%u verts), tri loop total %u ms\n", pf_pre, pf_vtx, pf_nvtx, pf_tri_loop);
    printf("[perf] raster() total %u ms for %u tris (%u fast-path); rows loop: fast %u ms, generic %u ms\n", pf_raster, pf_ntri, pf_ntri_fast, pf_rows_fast, pf_rows_gen);
    printf("[perf] clipped tris %u: tri_clipped total %u ms (of which raster %u ms)\n", pf_nclip, pf_clip, pf_clip_raster);
    printf("[perf] pixels: fast %u, generic %u\n", pf_px_fast, pf_px_gen);
#endif
    for (int i = 0; i < npcf; i++) {
        unsigned k = pcf[i].key;
        printf("[m3gcfg] fast=%u zt=%u zw=%u blend=%u func=%u clampwrap=%u tex>=128=%u texA=%u persp=%u : %u calls %u ms %u px %u spans = %u ns/px, %u px/span\n",
               k & 7, k >> 3 & 1, k >> 4 & 1, k >> 5 & 7, k >> 8 & 7, k >> 11 & 1, k >> 12 & 1, k >> 13 & 1, k >> 14 & 1, pcf[i].calls, pcf[i].ms, pcf[i].px, pcf[i].spans,
               pcf[i].px ? (unsigned)((uint64_t)pcf[i].ms * 1000000ull / pcf[i].px) : 0, pcf[i].spans ? pcf[i].px / pcf[i].spans : 0);
    }
    if (st_calls) printf("[m3g] %u render calls, %u ms inside N3.render (%u ms/call), %u spans, %u pixels\n", st_calls, st_ms, st_ms / st_calls, st_spans, st_px);
}

/* ---------------- Nokia M3D (com.nokia.mid.m3d) triangle rasterizer: the Java version was ~97% of the run time of those games ----------------
 * Per triangle set-up in float, per pixel in integers (barycentrics 2^30, perspective-correct texture with one 32-bit divide). */
#ifdef JZ_PROF
unsigned m3d_st_tri, m3d_st_tex, m3d_st_bbox, m3d_st_in, m3d_st_wr, m3d_st_rej;
#define STAT(x) x
#else
#define STAT(x)
#endif
typedef struct { float sx, sy, sz, iw, u, v; int32_t Z, IW, U, V; int ex; int32_t fx, fy; } m3dp;   /* fx, fy: Q8 position for the integer set-up */
/* screen-space position of a vertex (clip-space float bits v[0..3]); shared by every triangle that uses the vertex */
static void m3d_proj(const float *p, int h, int vx, int vy, int vw, int vh, m3dp *o) {
    float ww = p[3]; if (ww <= 0.0001f) ww = 0.0001f;
    float iw = 1.0f / ww; o->iw = iw;
    o->sx = vx + (p[0] * iw * 0.5f + 0.5f) * vw;
    o->sy = h - (vy + (p[1] * iw * 0.5f + 0.5f) * vh);
    o->sz = p[2] * iw; o->u = p[4]; o->v = p[5]; o->ex = 0;
}
/* integer depth and texture set-up values, computed only for vertices of triangles that survive culling */
static void m3d_proj_ex(m3dp *o, int useTex) {
    float z = o->sz * 1000000.0f; o->Z = z > 2.0e9f ? 2000000000 : z < -2.0e9f ? -2000000000 : (int32_t)z;
    if (useTex) { float q = o->iw; if (q > 100.0f) q = 100.0f; o->IW = (int32_t)(q * 16777216.0f); o->U = (int32_t)(o->u * q * 16777216.0f); o->V = (int32_t)(o->v * q * 16777216.0f); }
    o->ex = useTex ? 2 : 1;
}
static void m3d_tri(int32_t *col, int32_t *dep, int w, int h, m3dp *P0, m3dp *P1, m3dp *P2, int fl, int32_t *tex, int tw, int th, uint32_t base, int vx, int vy, int vw, int vh) {
    int cull = fl & 1, cullBack = fl & 2, useTex = (fl & 4) && tex, dtest = (fl & 8) && dep;
    m3dp *P[3] = { P0, P1, P2 };
    int minx, maxx, miny, maxy; int64_t dA0, dB0, dA1, dB1, c0, c1;
    if (m3d_fixed) {
        /* integer set-up: screen positions in Q8, barycentric steps in Q30 (same loop below) */
        int64_t X0 = P0->fx, Y0 = P0->fy, X1 = P1->fx, Y1 = P1->fy, X2 = P2->fx, Y2 = P2->fy;
        int64_t area = (X1 - X0) * (Y2 - Y0) - (X2 - X0) * (Y1 - Y0);
        if (area == 0) return;
        if (cull) { int front = area < 0; if (cullBack ? !front : front) return; }
        int64_t xmn = X0, xmx = X0, ymn = Y0, ymx = Y0;
        if (X1 < xmn) xmn = X1; if (X1 > xmx) xmx = X1; if (X2 < xmn) xmn = X2; if (X2 > xmx) xmx = X2;
        if (Y1 < ymn) ymn = Y1; if (Y1 > ymx) ymx = Y1; if (Y2 < ymn) ymn = Y2; if (Y2 > ymx) ymx = Y2;
        if (xmx < 0 || ymx < 0 || xmn > ((int64_t)w << 8) || ymn > ((int64_t)h << 8)) return;
        minx = xmn < 0 ? 0 : (int)(xmn >> 8); maxx = xmx > ((int64_t)w << 8) ? w : (int)(xmx >> 8) + 1; miny = ymn < 0 ? 0 : (int)(ymn >> 8); maxy = ymx > ((int64_t)h << 8) ? h : (int)(ymx >> 8) + 1;
        if (maxx > w) maxx = w; if (maxy > h) maxy = h;
        if (minx >= maxx || miny >= maxy) return;
        STAT(m3d_st_tri++; m3d_st_bbox += (unsigned)((maxx - minx) * (maxy - miny)); if (useTex) m3d_st_tex++;)
        dA0 = ((Y1 - Y2) << 38) / area; dB0 = ((X2 - X1) << 38) / area; dA1 = ((Y2 - Y0) << 38) / area; dB1 = ((X0 - X2) << 38) / area;
        const int64_t lq = (int64_t)1 << 36;
        if (dA0 > lq || dA0 < -lq || dB0 > lq || dB0 < -lq || dA1 > lq || dA1 < -lq || dB1 > lq || dB1 < -lq) return;
        int64_t px8 = ((int64_t)minx << 8) + 128, py8 = ((int64_t)miny << 8) + 128;
        c0 = (dA0 * (px8 - X2) + dB0 * (py8 - Y2)) >> 8;
        c1 = (dA1 * (px8 - X2) + dB1 * (py8 - Y2)) >> 8;
    } else {
        float sx[3] = { P0->sx, P1->sx, P2->sx }, sy[3] = { P0->sy, P1->sy, P2->sy };
        (void)vx; (void)vy; (void)vw; (void)vh;
        float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
        if (area == 0) return;
        if (cull) { int front = area < 0; if (cullBack ? !front : front) return; }
        float fminx = sx[0], fmaxx = sx[0], fminy = sy[0], fmaxy = sy[0];
        for (int i = 1; i < 3; i++) { if (sx[i] < fminx) fminx = sx[i]; if (sx[i] > fmaxx) fmaxx = sx[i]; if (sy[i] < fminy) fminy = sy[i]; if (sy[i] > fmaxy) fmaxy = sy[i]; }
        if (fmaxx < 0 || fmaxy < 0 || fminx > w || fminy > h) return;
        minx = fminx < 0 ? 0 : (int)fminx; maxx = fmaxx > w ? w : (int)fmaxx + 1; miny = fminy < 0 ? 0 : (int)fminy; maxy = fmaxy > h ? h : (int)fmaxy + 1;
        if (maxx > w) maxx = w; if (maxy > h) maxy = h;
        if (minx >= maxx || miny >= maxy) return;
        STAT(m3d_st_tri++; m3d_st_bbox += (unsigned)((maxx - minx) * (maxy - miny)); if (useTex) m3d_st_tex++;)
        /* w0 = A0*px + B0*py + C0 (and w1), from the edge functions */
        float inv = 1.0f / area;
        float A0, B0, C0, A1, B1, C1;
        A0 = (sy[1] - sy[2]) * inv; B0 = (sx[2] - sx[1]) * inv; C0 = (sx[1] * sy[2] - sx[2] * sy[1]) * inv;
        A1 = (sy[2] - sy[0]) * inv; B1 = (sx[0] - sx[2]) * inv; C1 = (sx[2] * sy[0] - sx[0] * sy[2]) * inv;
        float lim = 1.0e5f;
        if (A0 > lim || A0 < -lim || B0 > lim || B0 < -lim || A1 > lim || A1 < -lim || B1 > lim || B1 < -lim || C0 > lim * 100 || C0 < -lim * 100 || C1 > lim * 100 || C1 < -lim * 100) return;
        const float K = 1073741824.0f;   /* 2^30 */
        dA0 = (int64_t)(A0 * K); dB0 = (int64_t)(B0 * K); dA1 = (int64_t)(A1 * K); dB1 = (int64_t)(B1 * K);
        c0 = (int64_t)(((double)C0 + (double)A0 * (minx + 0.5) + (double)B0 * (miny + 0.5)) * K);
        c1 = (int64_t)(((double)C1 + (double)A1 * (minx + 0.5) + (double)B1 * (miny + 0.5)) * K);
    }
    int64_t one = 1LL << 30;
    for (int i = 0; i < 3; i++) if (P[i]->ex < (useTex ? 2 : 1)) m3d_proj_ex(P[i], useTex);
    int32_t Z[3] = { P0->Z, P1->Z, P2->Z }, IW[3] = { P0->IW, P1->IW, P2->IW }, U[3] = { P0->U, P1->U, P2->U }, V[3] = { P0->V, P1->V, P2->V };
    int opaque = (base & 0xffffff) == 0xffffff;
    uint32_t br = base >> 16 & 255, bg = base >> 8 & 255, bb = base & 255;
    for (int y = miny; y < maxy; y++, c0 += dB0, c1 += dB1) {
        int64_t w0 = c0, w1 = c1; int32_t *row = col + y * w; int32_t *drow = dep ? dep + y * w : NULL;
        for (int x = minx; x < maxx; x++, w0 += dA0, w1 += dA1) {
            int64_t w2 = one - w0 - w1;
            if ((w0 | w1 | w2) < 0) continue;
            STAT(m3d_st_in++;)
            int32_t z = (int32_t)((w0 * Z[0] + w1 * Z[1] + w2 * Z[2]) >> 30);
            if (dtest && z >= drow[x]) continue;
            uint32_t px = base;
            if (useTex) {
                int32_t ww = (int32_t)((w0 * IW[0] + w1 * IW[1] + w2 * IW[2]) >> 38);   /* 2^16 scale */
                if (ww <= 0) continue;
                int32_t nu = (int32_t)((w0 * U[0] + w1 * U[1] + w2 * U[2]) >> 38), nv = (int32_t)((w0 * V[0] + w1 * V[1] + w2 * V[2]) >> 38);
                int tx, ty;
                if (tw <= 128 && th <= 128 && nu >= 0 && nv >= 0 && nu < (1 << 22) && nv < (1 << 22)) { tx = (nu * tw) / ww; ty = (nv * th) / ww; }
                else { tx = (int)((int64_t)nu * tw / ww); ty = (int)((int64_t)nv * th / ww); }
                if (tx < 0) tx = 0; else if (tx >= tw) tx = tw - 1;
                if (ty < 0) ty = 0; else if (ty >= th) ty = th - 1;
                uint32_t t = (uint32_t)tex[ty * tw + tx];
                if ((t >> 24) < 128) continue;
                if (opaque) px = t;
                else {
                    uint32_t r = (t >> 16 & 255) * br, g = (t >> 8 & 255) * bg, b = (t & 255) * bb;
                    r = (r + 1 + (r >> 8)) >> 8; g = (g + 1 + (g >> 8)) >> 8; b = (b + 1 + (b >> 8)) >> 8;
                    px = r << 16 | g << 8 | b;
                }
            }
            if (dtest) drow[x] = z;
            STAT(m3d_st_wr++;)
            row[x] = (int32_t)(px | 0xff000000u);
        }
    }
}

static void m3d_rast(slot_t *a) {
    m3d_fixed = 0;
    if (!a[0] || !a[4] || !a[5] || !a[6]) return;
    const int32_t *vv[3] = { ARR32(a[4]), ARR32(a[5]), ARR32(a[6]) }; m3dp pp[3];
    for (int i = 0; i < 3; i++) { float f[6]; for (int e = 0; e < 6; e++) f[e] = b2f(vv[i][e]); m3d_proj(f, a[3], a[12], a[13], a[14], a[15], &pp[i]); }
    m3d_tri(ARR32(a[0]), a[1] ? ARR32(a[1]) : NULL, a[2], a[3], &pp[0], &pp[1], &pp[2], a[7], a[8] ? ARR32(a[8]) : NULL, a[9], a[10], (uint32_t)a[11], a[12], a[13], a[14], a[15]);
}
/* dot product of a matrix row-column pair where zero and one terms of the second operand are skipped:
   x*0 adds nothing and x*1 is exactly x, so the result is the same as the full sum (apart from the sign of an exact zero) */
static inline float mdot4(const int32_t *m, int rr, const int32_t *t, int c) {
    float s = 0; int first = 1;
    for (int k = 0; k < 4; k++) {
        int32_t tb = t[c * 4 + k]; if ((tb << 1) == 0) continue;
        float a = b2f(m[k * 4 + rr]), p = tb == 0x3f800000 ? a : a * b2f(tb);
        if (first) { s = p; first = 0; } else s += p;
    }
    return s;
}
/* m = m * t (column-major) */
static void m3d_mulm(slot_t *a) {
    if (!a[0] || !a[1]) return;
    int32_t *m = ARR32(a[0]), *t = ARR32(a[1]); float r[16];
    for (int c = 0; c < 4; c++) for (int rr = 0; rr < 4; rr++) r[c * 4 + rr] = mdot4(m, rr, t, c);
    for (int i = 0; i < 16; i++) m[i] = f2b(r[i]);
}
/* m = m * translate(x,y,z): only column 3 changes (same arithmetic as the full product with the translation matrix) */
static void m3d_transl(slot_t *a) {
    if (!a[0]) return;
    int32_t *m = ARR32(a[0]); float x = b2f(a[1]), y = b2f(a[2]), z = b2f(a[3]), r[4];
    for (int rr = 0; rr < 4; rr++) {
        float s = 0; int first = 1; const float t[3] = { x, y, z };
        for (int k = 0; k < 3; k++) {
            uint32_t tb = f2b(t[k]); if ((tb << 1) == 0) continue;
            float p = tb == 0x3f800000 ? b2f(m[k * 4 + rr]) : b2f(m[k * 4 + rr]) * t[k];
            if (first) { s = p; first = 0; } else s += p;
        }
        float mm = b2f(m[12 + rr]); r[rr] = first ? mm : s + mm;
    }
    for (int rr = 0; rr < 4; rr++) m[12 + rr] = f2b(r[rr]);
}
/* m = m * scale(x,y,z): columns 0..2 are multiplied */
static void m3d_scal(slot_t *a) {
    if (!a[0]) return;
    int32_t *m = ARR32(a[0]); const float t[3] = { b2f(a[1]), b2f(a[2]), b2f(a[3]) };
    for (int c = 0; c < 3; c++) for (int rr = 0; rr < 4; rr++) {
        uint32_t tb = f2b(t[c]), mb = (uint32_t)m[c * 4 + rr];
        m[c * 4 + rr] = (int32_t)((tb << 1) == 0 ? 0 : tb == 0x3f800000 ? mb : f2b(b2f(mb) * t[c]));
    }
}
/* whole glDrawElements/glDrawArrays path: transform, near-plane clip, rasterize.
 * cfg: 0 w, 1 h, 2 vSize, 3 vstep, 4 tstep, 5 count, 6 flags(1 cull,2 cullBack,4 tex,8 depth), 7 tw, 8 th, 9 base, 10..13 viewport, 14 first (indices==NULL) */
typedef struct { float p[6]; } m3dv;
#define FABS(x) ((x) < 0 ? -(x) : (x))
#ifndef M3D_REJECT
#define M3D_REJECT 1
#endif
/* Whole-call rejection: the model-space box of the vertices a call uses is tested against the screen/near planes in clip space.
   Conservative (3 px + rounding margin, and only when every vertex has w > 0), so a call is only dropped when none of its triangles could
   touch a pixel; this never changes the picture, it just skips the per-vertex float work for blocks that are off screen or behind the camera. */
static int m3d_offscreen(const float *m, const int8_t *vp, int vlen, int vstep, int vSize, const uint8_t *ix, int first, int count, int bw, int bh, int vx, int vy, int vw, int vh) {
    int n = count / 3 * 3; if (n < 3 || vw <= 0 || vh <= 0) return 0;
    int lo[3] = { 127, 127, 127 }, hi[3] = { -128, -128, -128 };
    for (int k = 0; k < n; k++) {
        int id = ix ? ix[k] : first + k, p = id * vstep;
        if (id < 0 || p < 0 || p + 1 >= vlen) return 0;
        int v[3] = { vp[p], vp[p + 1], vSize > 2 && p + 2 < vlen ? vp[p + 2] : 0 };
        for (int e = 0; e < 3; e++) { if (v[e] < lo[e]) lo[e] = v[e]; if (v[e] > hi[e]) hi[e] = v[e]; }
    }
    float fl[3] = { (float)lo[0], (float)lo[1], (float)lo[2] }, fh[3] = { (float)hi[0], (float)hi[1], (float)hi[2] };
    const float M = 3.0f;
    float Lq = (-M - vx) / vw * 2.0f - 1.0f, Rq = (bw + M - vx) / vw * 2.0f - 1.0f, Bq = (-M - vy) / vh * 2.0f - 1.0f, Tq = (bh + M - vy) / vh * 2.0f - 1.0f;
    /* rows of clip x, y, z, w as (a, b, c, d) */
    #define ROW(r, e) m[(e) * 4 + (r)]
    float pl[6][4];   /* 0 left, 1 right, 2 top, 3 bottom, 4 near (z+w), 5 w */
    for (int e = 0; e < 4; e++) {
        float X = ROW(0, e), Y = ROW(1, e), Z = ROW(2, e), W = ROW(3, e);
        pl[0][e] = X - Lq * W; pl[1][e] = Rq * W - X; pl[2][e] = Tq * W - Y; pl[3][e] = Y - Bq * W; pl[4][e] = Z + W; pl[5][e] = W;
    }
    #undef ROW
    float mx[6], mn5;
    for (int q = 0; q < 6; q++) {
        float *c = pl[q]; float top = c[3], mag = FABS(c[3]), bot = c[3];
        for (int e = 0; e < 3; e++) {
            float a = c[e], l = a * fl[e], h = a * fh[e];
            top += l > h ? l : h; bot += l < h ? l : h;
            mag += FABS(l) > FABS(h) ? FABS(l) : FABS(h);
        }
        mx[q] = top - mag * 1e-4f - 1e-3f;   /* shrink the maximum by the rounding margin: reject only when it is still negative */
        if (q == 5) mn5 = bot - mag * 1e-4f;
    }
    if (mx[4] < 0) return 1;                  /* every vertex behind the near plane: the original drops these too */
    if (mn5 <= 1e-3f) return 0;               /* some vertex may have w <= 0: leave to the exact path */
    return mx[0] < 0 || mx[1] < 0 || mx[2] < 0 || mx[3] < 0;
}

typedef struct { int64_t p[6]; } m3dvi;    /* clip-space x y z w (Q32 >> sh) and texture u v (Q16) */
static union { m3dv f[256]; m3dvi i[256]; } m3d_cache;
static m3dp m3d_pcache[256];
static uint32_t m3d_stamp[256], m3d_pstamp[256], m3d_gen;
static int m3d_cache_mode = -1; /* -1 uninit, 0 float, 1 int */
static uint32_t m3d_cache_begin(int mode) {
    uint32_t gen = ++m3d_gen;
    if (m3d_cache_mode != mode || gen == 0) {
        memset(m3d_stamp, 0, sizeof m3d_stamp);
        memset(m3d_pstamp, 0, sizeof m3d_pstamp);
        m3d_cache_mode = mode;
        gen = m3d_gen = 1;
    }
    return gen;
}
static void m3d_drawtris_impl(slot_t *a) {
    m3d_fixed = 0;
    if (!a[0] || !a[2] || !a[3] || !a[6] || !a[7]) return;
    int32_t *col = ARR32(a[0]), *dep = a[1] ? ARR32(a[1]) : NULL; const int32_t *c = ARR32(a[2]);
    const int8_t *vp = (const int8_t *)(OW(a[3]) + 2), *tp = a[4] ? (const int8_t *)(OW(a[4]) + 2) : NULL;
    const uint8_t *ix = a[5] ? (const uint8_t *)(OW(a[5]) + 2) : NULL;
    const int32_t *mv = ARR32(a[6]), *pr = ARR32(a[7]); int32_t *tex = a[8] ? ARR32(a[8]) : NULL;
    int w = c[0], h = c[1], vSize = c[2], vstep = c[3], tstep = c[4], count = c[5], fl = c[6], first = c[14];
    int useTex = (fl & 4) && tp && tex;
    int vlen = ALEN(a[3]), tlen = a[4] ? ALEN(a[4]) : 0;
    /* byte texture coordinates are raw (0/1 = the whole texture, as in GL); old-style 0..255 data is normalized */
    float tscale = 1.0f / 255.0f;
    if (useTex) { int big = 0; for (int q = 0; q < tlen; q++) { int v = tp[q]; if (v > 1 || v < -1) { big = 1; break; } } if (!big) tscale = 1.0f; }
    float m[16];
    for (int cc = 0; cc < 4; cc++) for (int r = 0; r < 4; r++) {
        float s = 0; int first = 1;
        for (int k = 0; k < 4; k++) {
            int32_t pb = pr[k * 4 + r], vb = mv[cc * 4 + k]; if ((pb << 1) == 0 || (vb << 1) == 0) continue;   /* a zero factor adds nothing */
            float p = b2f(pb) * b2f(vb); if (first) { s = p; first = 0; } else s += p;
        }
        m[cc * 4 + r] = s;
    }
    if (M3D_REJECT && m3d_offscreen(m, vp, vlen, vstep, vSize, ix, first, count, w, h, c[10], c[11], c[12], c[13])) { STAT(m3d_st_rej++;) return; }
    m3dv *cache = m3d_cache.f; m3dp *pcache = m3d_pcache;
    uint32_t *stamp = m3d_stamp, *pstamp = m3d_pstamp;
    uint32_t gen = m3d_cache_begin(0);
    int ixlen = a[5] ? ALEN(a[5]) : 0;
    for (int i = 0; i + 2 < count; i += 3) {
        m3dv tv[3]; int tid[3];
        for (int k = 0; k < 3; k++) {
            if (ix && i + k >= ixlen) return;
            int id = ix ? ix[i + k] : first + i + k; tid[k] = id;
            m3dv *o = &tv[k];
            if (id >= 0 && id < 256 && stamp[id] == gen) { *o = cache[id]; }
            else {
                int64_t p = (int64_t)id * vstep, q = (int64_t)id * tstep;
                if (p < 0 || p + 1 >= vlen) return;
                float x = vp[p], y = vp[p + 1], z = vSize > 2 && p + 2 < vlen ? vp[p + 2] : 0;
                o->p[0] = m[0] * x + m[4] * y + m[8] * z + m[12];
                o->p[1] = m[1] * x + m[5] * y + m[9] * z + m[13];
                o->p[2] = m[2] * x + m[6] * y + m[10] * z + m[14];
                o->p[3] = m[3] * x + m[7] * y + m[11] * z + m[15];
                if (useTex) { if (q < 0 || q + 1 >= tlen) return; o->p[4] = (tscale == 1.0f ? (float)tp[q] : (tp[q] & 255) * tscale); o->p[5] = (tscale == 1.0f ? (float)tp[q + 1] : (tp[q + 1] & 255) * tscale); }
                if (id >= 0 && id < 256) { cache[id] = *o; stamp[id] = gen; }
            }
        }
        float d[3]; for (int k = 0; k < 3; k++) d[k] = tv[k].p[2] + tv[k].p[3];
        if (d[0] <= 0 && d[1] <= 0 && d[2] <= 0) continue;
        m3dv out[4]; int n = 0; const int whole = d[0] > 0 && d[1] > 0 && d[2] > 0;
        if (whole) { out[0] = tv[0]; out[1] = tv[1]; out[2] = tv[2]; n = 3; }
        else for (int k = 0; k < 3; k++) {
            int j = (k + 1) % 3;
            if (d[k] > 0) out[n++] = tv[k];
            if ((d[k] > 0) != (d[j] > 0)) { float t = d[k] / (d[k] - d[j]); for (int e = 0; e < 6; e++) out[n].p[e] = tv[k].p[e] + (tv[j].p[e] - tv[k].p[e]) * t; n++; }
        }
        for (int t = 0; t < n - 2; t++) {
            const m3dv *A = &out[0], *B = t == 0 ? &out[1] : &out[2], *C = t == 0 ? &out[2] : &out[3];
            m3dp tmp[3], *pp[3]; const m3dv *src[3] = { A, B, C };
            for (int e = 0; e < 3; e++) {
                int id = -1;
                if (whole) id = tid[e];
                if (whole && id >= 0 && id < 256) {
                    if (pstamp[id] != gen) { m3d_proj(src[e]->p, h, c[10], c[11], c[12], c[13], &pcache[id]); pstamp[id] = gen; }
                    pp[e] = &pcache[id];
                } else { m3d_proj(src[e]->p, h, c[10], c[11], c[12], c[13], &tmp[e]); pp[e] = &tmp[e]; }
            }
            m3d_tri(col, dep, w, h, pp[0], pp[1], pp[2], fl, tex, c[7], c[8], (uint32_t)c[9], c[10], c[11], c[12], c[13]);
        }
    }
}


/* ================= Nokia M3D, integer pipeline (default): the game's 16.16 values stay integers from matrix to pixel ================= */
static inline int32_t m3d_sat32(int64_t v) { return v > 2147483647LL ? 2147483647 : v < -2147483648LL ? (int32_t)-2147483648LL : (int32_t)v; }
static inline int32_t m3d_qd(double v) { v *= 65536.0; return m3d_sat32((int64_t)(v < 0 ? v - 0.5 : v + 0.5)); }
/* m = m * t, 16.16 column-major */
static void m3d_imul_core(int32_t *m, const int32_t *t) {
    int32_t r[16];
    for (int c = 0; c < 4; c++) for (int rr = 0; rr < 4; rr++) {
        int64_t s = (int64_t)m[rr] * t[c * 4] + (int64_t)m[4 + rr] * t[c * 4 + 1] + (int64_t)m[8 + rr] * t[c * 4 + 2] + (int64_t)m[12 + rr] * t[c * 4 + 3];
        r[c * 4 + rr] = m3d_sat32((s + 0x8000) >> 16);
    }
    memcpy(m, r, sizeof r);
}
static void m3d_imul(slot_t *a) { if (a[0] && a[1]) m3d_imul_core(ARR32(a[0]), ARR32(a[1])); }
static void m3d_itransl(slot_t *a) {
    if (!a[0]) return;
    int32_t *m = ARR32(a[0]); int64_t x = (int32_t)a[1], y = (int32_t)a[2], z = (int32_t)a[3];
    for (int rr = 0; rr < 4; rr++) { int64_t s = (int64_t)m[rr] * x + (int64_t)m[4 + rr] * y + (int64_t)m[8 + rr] * z; m[12 + rr] = m3d_sat32((int64_t)m[12 + rr] + ((s + 0x8000) >> 16)); }
}
static void m3d_iscal(slot_t *a) {
    if (!a[0]) return;
    int32_t *m = ARR32(a[0]); int64_t t[3] = { (int32_t)a[1], (int32_t)a[2], (int32_t)a[3] };
    for (int c = 0; c < 3; c++) for (int rr = 0; rr < 4; rr++) m[c * 4 + rr] = m3d_sat32(((int64_t)m[c * 4 + rr] * t[c] + 0x8000) >> 16);
}
static void m3d_irot(slot_t *a) {
    if (!a[0]) return;
    int32_t *m = ARR32(a[0]);
    double ang = (double)(int32_t)a[1] / 65536.0 * 0.017453292519943295, x = (int32_t)a[2] / 65536.0, y = (int32_t)a[3] / 65536.0, z = (int32_t)a[4] / 65536.0;
    double len = fp_sqrt(x * x + y * y + z * z); if (len == 0) return;
    x /= len; y /= len; z /= len;
    double c = fp_cos(ang), s = fp_sin(ang), k = 1 - c;
    int32_t t[16] = { 0 };
    t[0] = m3d_qd(x * x * k + c); t[1] = m3d_qd(y * x * k + z * s); t[2] = m3d_qd(z * x * k - y * s);
    t[4] = m3d_qd(x * y * k - z * s); t[5] = m3d_qd(y * y * k + c); t[6] = m3d_qd(z * y * k + x * s);
    t[8] = m3d_qd(x * z * k + y * s); t[9] = m3d_qd(y * z * k - x * s); t[10] = m3d_qd(z * z * k + c); t[15] = 65536;
    m3d_imul_core(m, t);
}
static void m3d_ifrus(slot_t *a) {
    if (!a[0]) return;
    double l = (int32_t)a[1] / 65536.0, r = (int32_t)a[2] / 65536.0, b = (int32_t)a[3] / 65536.0, t = (int32_t)a[4] / 65536.0, n = (int32_t)a[5] / 65536.0, f = (int32_t)a[6] / 65536.0;
    if (r == l || t == b || f == n) return;
    int32_t q[16] = { 0 };
    q[0] = m3d_qd(2 * n / (r - l)); q[5] = m3d_qd(2 * n / (t - b)); q[8] = m3d_qd((r + l) / (r - l)); q[9] = m3d_qd((t + b) / (t - b));
    q[10] = m3d_qd(-(f + n) / (f - n)); q[11] = -65536; q[14] = m3d_qd(-2 * f * n / (f - n));
    m3d_imul_core(ARR32(a[0]), q);
}
static void m3d_optf(slot_t *a) { a[0] = m3d_all_float; }

/* screen set-up of one vertex in integers: see m3d_proj / m3d_proj_ex for the float original */
static void m3d_proj_i(const int64_t *p, int sh, int h, int vx, int vy, int vw, int vh, int useTex, m3dp *o) {
    int64_t w = p[3], wmin = 429496 >> sh; if (wmin < 1) wmin = 1; if (w < wmin) w = wmin;
    uint64_t R = ((uint64_t)1 << 62) / (uint64_t)w;
    int64_t nd[3];
    for (int k = 0; k < 3; k++) {
        int64_t v = p[k], av = v < 0 ? -v : v, q;
        if (av >= w * 1024) q = (int64_t)1024 << 16; else q = (int64_t)mulhi62((uint64_t)av << 16, R);   /* beyond 1024 screen widths: clamp */
        nd[k] = v < 0 ? -q : q;
    }
    int64_t fx = ((int64_t)vx << 8) + (((nd[0] + 65536) * vw) >> 9), fy = ((int64_t)(h - vy) << 8) - (((nd[1] + 65536) * vh) >> 9);
    const int64_t lim = (int64_t)30000 << 8;
    o->fx = (int32_t)(fx > lim ? lim : fx < -lim ? -lim : fx); o->fy = (int32_t)(fy > lim ? lim : fy < -lim ? -lim : fy);
    int64_t z = (nd[2] * 1000000) >> 16; o->Z = z > 2000000000 ? 2000000000 : z < -2000000000 ? -2000000000 : (int32_t)z;
    if (useTex) {
        uint64_t iw = R >> (6 + sh); if (iw > ((uint64_t)100 << 24)) iw = (uint64_t)100 << 24;
        o->IW = (int32_t)iw; o->U = m3d_sat32((p[4] * (int64_t)iw) >> 16); o->V = m3d_sat32((p[5] * (int64_t)iw) >> 16);
    }
    o->ex = useTex ? 2 : 1;
}
static void m3d_drawtris_i_impl(slot_t *a) {
    m3d_fixed = 1;
    if (!a[0] || !a[2] || !a[3] || !a[6] || !a[7]) return;
    int32_t *col = ARR32(a[0]), *dep = a[1] ? ARR32(a[1]) : NULL; const int32_t *c = ARR32(a[2]);
    const int8_t *vp = (const int8_t *)(OW(a[3]) + 2), *tp = a[4] ? (const int8_t *)(OW(a[4]) + 2) : NULL;
    const uint8_t *ix = a[5] ? (const uint8_t *)(OW(a[5]) + 2) : NULL;
    const int32_t *mv = ARR32(a[6]), *pr = ARR32(a[7]); int32_t *tex = a[8] ? ARR32(a[8]) : NULL;
    int w = c[0], h = c[1], vSize = c[2], vstep = c[3], tstep = c[4], count = c[5], fl = c[6], first = c[14];
    int useTex = (fl & 4) && tp && tex;
    int vlen = ALEN(a[3]), tlen = a[4] ? ALEN(a[4]) : 0;
    int norm = 1;   /* byte texture coordinates are raw (0/1 = the whole texture, as in GL); old-style 0..255 data is normalized */
    if (useTex) { int big = 0; for (int q = 0; q < tlen; q++) { int v = tp[q]; if (v > 1 || v < -1) { big = 1; break; } } if (!big) norm = 0; }
    int64_t M[16], mx = 0;
    for (int cc = 0; cc < 4; cc++) for (int r = 0; r < 4; r++) {
        int64_t s = 0; for (int k = 0; k < 4; k++) s += (int64_t)pr[k * 4 + r] * mv[cc * 4 + k];
        M[cc * 4 + r] = s; if (s > mx) mx = s; if (-s > mx) mx = -s;
    }
    float mf[16]; for (int i = 0; i < 16; i++) mf[i] = (float)M[i] * 2.3283064365386963e-10f;
    if (M3D_REJECT && m3d_offscreen(mf, vp, vlen, vstep, vSize, ix, first, count, w, h, c[10], c[11], c[12], c[13])) { STAT(m3d_st_rej++;) return; }
    int sh = 0; while ((mx >> sh) > ((int64_t)1 << 35)) sh++;
    int64_t Ms[16]; for (int i = 0; i < 16; i++) Ms[i] = M[i] >> sh;
    m3dvi *cache = m3d_cache.i; m3dp *pcache = m3d_pcache;
    uint32_t *stamp = m3d_stamp, *pstamp = m3d_pstamp;
    uint32_t gen = m3d_cache_begin(1);
    int ixlen = a[5] ? ALEN(a[5]) : 0;
    for (int i = 0; i + 2 < count; i += 3) {
        m3dvi tv[3]; int tid[3];
        for (int k = 0; k < 3; k++) {
            if (ix && i + k >= ixlen) return;
            int id = ix ? ix[i + k] : first + i + k; tid[k] = id;
            m3dvi *o = &tv[k];
            if (id >= 0 && id < 256 && stamp[id] == gen) { *o = cache[id]; }
            else {
                int64_t p = (int64_t)id * vstep, q = (int64_t)id * tstep;
                if (p < 0 || p + 1 >= vlen) return;
                int64_t x = vp[p], y = vp[p + 1], z = vSize > 2 && p + 2 < vlen ? vp[p + 2] : 0;
                for (int e = 0; e < 4; e++) o->p[e] = Ms[e] * x + Ms[4 + e] * y + Ms[8 + e] * z + Ms[12 + e];
                if (useTex) {
                    if (q < 0 || q + 1 >= tlen) return;
                    o->p[4] = norm ? (int64_t)(((tp[q] & 255) << 16) / 255) : (int64_t)tp[q] << 16;
                    o->p[5] = norm ? (int64_t)(((tp[q + 1] & 255) << 16) / 255) : (int64_t)tp[q + 1] << 16;
                }
                if (id >= 0 && id < 256) { cache[id] = *o; stamp[id] = gen; }
            }
        }
        int64_t d[3]; for (int k = 0; k < 3; k++) d[k] = tv[k].p[2] + tv[k].p[3];
        if (d[0] <= 0 && d[1] <= 0 && d[2] <= 0) continue;
        m3dvi out[4]; int n = 0; const int whole = d[0] > 0 && d[1] > 0 && d[2] > 0;
        if (whole) { out[0] = tv[0]; out[1] = tv[1]; out[2] = tv[2]; n = 3; }
        else for (int k = 0; k < 3; k++) {
            int j = (k + 1) % 3;
            if (d[k] > 0) out[n++] = tv[k];
            if ((d[k] > 0) != (d[j] > 0)) { int64_t t = (d[k] << 16) / (d[k] - d[j]); for (int e = 0; e < 6; e++) out[n].p[e] = tv[k].p[e] + (((tv[j].p[e] - tv[k].p[e]) * t) >> 16); n++; }
        }
        for (int t = 0; t < n - 2; t++) {
            const m3dvi *A = &out[0], *B = t == 0 ? &out[1] : &out[2], *C = t == 0 ? &out[2] : &out[3];
            m3dp tmp[3], *pp[3]; const m3dvi *src[3] = { A, B, C };
            for (int e = 0; e < 3; e++) {
                int id = whole ? tid[e] : -1;
                if (id >= 0 && id < 256) {
                    if (pstamp[id] != gen) { m3d_proj_i(src[e]->p, sh, h, c[10], c[11], c[12], c[13], useTex, &pcache[id]); pstamp[id] = gen; }
                    pp[e] = &pcache[id];
                } else { m3d_proj_i(src[e]->p, sh, h, c[10], c[11], c[12], c[13], useTex, &tmp[e]); pp[e] = &tmp[e]; }
            }
            m3d_tri(col, dep, w, h, pp[0], pp[1], pp[2], fl, tex, c[7], c[8], (uint32_t)c[9], c[10], c[11], c[12], c[13]);
        }
    }
}

/* Nokia DirectGraphics.drawPixels(byte[]...) conversion to ARGB with flip/rotate (Java version: ~5000 bytecodes per call) */

#ifdef JZ_PROF
/* per-call timing by bounding-box pixel class, to separate per-call/triangle setup cost from per-pixel cost (fit offline) */
unsigned m3d_bk[8][6];   /* calls, ms, tris, bbox px, inside px, drawn px */
extern uint64_t plat_time_ms(void);
static void m3d_timed(slot_t *a, void (*f)(slot_t *)) {
    unsigned t0 = m3d_st_tri, b0 = m3d_st_bbox, i0 = m3d_st_in, w0 = m3d_st_wr; uint64_t T = plat_time_ms();
    f(a);
    unsigned ms = (unsigned)(plat_time_ms() - T), bb = m3d_st_bbox - b0;
    int k = bb == 0 ? 0 : bb < 300 ? 1 : bb < 1000 ? 2 : bb < 2500 ? 3 : bb < 5000 ? 4 : bb < 10000 ? 5 : 6;
    m3d_bk[k][0]++; m3d_bk[k][1] += ms; m3d_bk[k][2] += m3d_st_tri - t0; m3d_bk[k][3] += bb; m3d_bk[k][4] += m3d_st_in - i0; m3d_bk[k][5] += m3d_st_wr - w0;
}
static void m3d_drawtris(slot_t *a) { m3d_timed(a, m3d_drawtris_impl); }
static void m3d_drawtrisi(slot_t *a) { m3d_timed(a, m3d_drawtris_i_impl); }
#else
#define m3d_drawtris m3d_drawtris_impl
#define m3d_drawtrisi m3d_drawtris_i_impl
#endif
static void i2d_cv(slot_t *a) {
    if (!a[0] || !a[2]) return;
    uint16_t *pix = (uint16_t *)ARR16(a[0]); uint8_t *al = a[1] ? ARR8(a[1]) : NULL; const uint8_t *d = ARR8(a[2]);
    int fmt = a[3], x = a[4], y = a[5], w = a[6], width = a[7], height = a[8];
    int bpp = fmt == 96 || fmt == 97 ? 1 : fmt == 98 ? 2 : fmt == 99 ? 3 : 4;
    if (w <= 0 || width <= 0 || height <= 0 || x < 0 || y < 0) return;
    int64_t need_px = (int64_t)(y + height - 1) * w + x + width;
    if (need_px > ALEN(a[0]) || (al && need_px > ALEN(a[1]))) return;
    if ((int64_t)width * height * bpp > ALEN(a[2])) return;
    for (int j = 0; j < height; j++) {
        uint16_t *po = pix + (y + j) * w + x; uint8_t *ao = al ? al + (y + j) * w + x : NULL;
        for (int i = 0; i < width; i++) {
            unsigned r, g, b, aa = 255;
            switch (fmt) {
            case 96: r = g = b = 255; aa = *d++; break;
            case 97: r = g = b = *d++; break;
            case 98: r = g = b = d[0]; aa = d[1]; d += 2; break;
            case 99: r = d[0]; g = d[1]; b = d[2]; d += 3; break;
            default: r = d[0]; g = d[1]; b = d[2]; aa = d[3]; d += 4; break;
            }
            po[i] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            if (ao) ao[i] = (uint8_t)aa;
        }
    }
}
static void m3d_dpx(slot_t *a) {
    if (!a[0] || !a[2]) return;
    const uint8_t *p = (const uint8_t *)(OW(a[0]) + 2), *mk = a[1] ? (const uint8_t *)(OW(a[1]) + 2) : NULL; uint32_t *out = (uint32_t *)ARR32(a[2]);
    int off = a[3], scan = a[4], w = a[5], h = a[6], bits = a[7], mode = a[8], m = a[9];
    int plen = ALEN(a[0]), mlen = a[1] ? ALEN(a[1]) : 0, rot = m & 0x1ff, fh = (m & 8192) != 0, fv = (m & 16384) != 0;
    if (w <= 0 || h <= 0 || scan <= 0 || (bits != 1 && bits != 2 && bits != 4 && bits != 8)) return;
    if ((int64_t)w * h > ALEN(a[2])) return;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        uint32_t v, al = 255, px;
        if (bits == 8) {
            int k = off + j * scan + i; if (k < 0 || k >= plen) { px = 0; goto put; }
            v = p[k]; if (mk && k < mlen && mk[k] == 0) al = 0;
            if (mode == 2) px = al << 24 | ((v >> 5) * 255 / 7) << 16 | (((v >> 2) & 7) * 255 / 7) << 8 | (v & 3) * 85;
            else px = al << 24 | v * 0x010101u;
        } else {
            int k, sh;
            if (mode == 1) {   /* 8 pixels per byte down a column; the offset counts pixels */
                int yy = off / scan + j, xx = off % scan + i; k = (yy >> 3) * scan + xx; sh = yy & 7;
                if (k < 0 || k >= plen) { px = 0; goto put; }
                v = (p[k] >> sh) & 1; if (mk && (k >= mlen || !((mk[k] >> sh) & 1))) al = 0;
            } else {
                int per = 8 / bits, pix = off + j * scan + i; k = pix / per; sh = (per - 1 - pix % per) * bits;
                if (k < 0 || k >= plen) { px = 0; goto put; }
                v = (p[k] >> sh) & ((1 << bits) - 1); if (mk && (k >= mlen || !((mk[k] >> sh) & ((1 << bits) - 1)))) al = 0;
            }
            if (bits == 1) v ^= 1;
            px = al << 24 | (v * 255 / ((1 << bits) - 1)) * 0x010101u;
        }
    put:;
        { int i1 = fh ? w - 1 - i : i, j1 = fv ? h - 1 - j : j, d;
          if (rot == 180) d = w * h - 1 - (j1 * w + i1); else if (rot == 90) d = i1 * h + (h - 1 - j1); else if (rot == 270) d = (w - 1 - i1) * h + j1; else d = j1 * w + i1;
          out[d] = px; }
    }
}
#ifndef G_HOST
#include "fpmath.h"
#define M3_SQRT fp_sqrt
#define M3_SIN fp_sin
#define M3_COS fp_cos
#define M3_ACOS fp_acos
#endif

/* ---- scene-graph helpers (exact C ports of the Java code they replace: same float operation order) ---- */
/* a = a * b (4x4, row-major) */
static void g_mul(float *a, const float *b) {
    float r[16];
    for (int i = 0; i < 16; i += 4) {
        float a0 = a[i], a1 = a[i + 1], a2 = a[i + 2], a3 = a[i + 3];
        r[i] = a0 * b[0] + a1 * b[4] + a2 * b[8] + a3 * b[12];
        r[i + 1] = a0 * b[1] + a1 * b[5] + a2 * b[9] + a3 * b[13];
        r[i + 2] = a0 * b[2] + a1 * b[6] + a2 * b[10] + a3 * b[14];
        r[i + 3] = a0 * b[3] + a1 * b[7] + a2 * b[11] + a3 * b[15];
    }
    memcpy(a, r, sizeof r);
}
/* a = a * b for affine a and b (last row 0 0 0 1 is kept) */
static void g_aff(float *a, const float *b) {
    float r[16];
    float b0 = b[0], b1 = b[1], b2 = b[2], b3 = b[3], b4 = b[4], b5 = b[5], b6 = b[6], b7 = b[7], b8 = b[8], b9 = b[9], b10 = b[10], b11 = b[11];
    for (int i = 0; i < 12; i += 4) {
        float a0 = a[i], a1 = a[i + 1], a2 = a[i + 2];
        r[i] = a0 * b0 + a1 * b4 + a2 * b8;
        r[i + 1] = a0 * b1 + a1 * b5 + a2 * b9;
        r[i + 2] = a0 * b2 + a1 * b6 + a2 * b10;
        r[i + 3] = a0 * b3 + a1 * b7 + a2 * b11 + a[i + 3];
    }
    memcpy(a, r, 12 * sizeof(float));
}
static void g_transl(float *m, float tx, float ty, float tz) {
    for (int i = 0; i < 4; i++) m[i * 4 + 3] = m[i * 4 + 3] + (m[i * 4] * tx + m[i * 4 + 1] * ty + m[i * 4 + 2] * tz);
}
static void g_scale(float *m, float sx, float sy, float sz) {
    for (int i = 0; i < 4; i++) { m[i * 4] *= sx; m[i * 4 + 1] *= sy; m[i * 4 + 2] *= sz; }
}
/* m = m * rotation(angle degrees about the axis); returns 1 (and leaves m alone) if the axis has zero length */
static int g_rot(float *m, float angle, float ax, float ay, float az) {
    double l = M3_SQRT((double)(ax * ax + ay * ay + az * az));
    if (l == 0.0 || l != l) return 1;
    double r = (double)angle * 3.14159265358979 / 180.0, c = M3_COS(r), s = M3_SIN(r), x = ax / l, y = ay / l, z = az / l, t = 1.0 - c;
    float R[16] = { 0 };
    R[0] = (float)(t * x * x + c); R[1] = (float)(t * x * y - s * z); R[2] = (float)(t * x * z + s * y);
    R[4] = (float)(t * x * y + s * z); R[5] = (float)(t * y * y + c); R[6] = (float)(t * y * z - s * x);
    R[8] = (float)(t * x * z - s * y); R[9] = (float)(t * y * z + s * x); R[10] = (float)(t * z * z + c); R[15] = 1.0f;
    g_mul(m, R);
    return 0;
}
/* keyframe interpolation between p and q (nc components) */
static void g_kmix(const float *p, const float *q, float u, float *out, int nc, int interp) {
    if ((interp == 177 || interp == 179) && nc == 4) {
        double d = p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3]; float sg = 1.0f; if (d < 0) { d = -d; sg = -1.0f; }
        double s0, s1;
        if (d > 0.9995) { s0 = 1 - u; s1 = u * sg; }
        else { double th = M3_ACOS(d), sn = M3_SIN(th); if (sn == 0.0) { s0 = 1 - u; s1 = u * sg; } else { s0 = M3_SIN((1 - u) * th) / sn; s1 = M3_SIN(u * th) / sn * sg; } }
        double l = 0;
        for (int k = 0; k < 4; k++) { out[k] = (float)(s0 * p[k] + s1 * q[k]); l += out[k] * out[k]; }
        l = M3_SQRT(l);
        if (l > 0) for (int k = 0; k < 4; k++) out[k] = (float)(out[k] / l);
        return;
    }
    for (int k = 0; k < nc; k++) out[k] = p[k] + (q[k] - p[k]) * u;
}
static void g_kfs(const int32_t *times, const float *vals, float *out, int nc, int interp, int repeat, int duration, int a, int b, float t) {
    if (!times || !vals || !out || nc <= 0 || a < 0 || b < a || duration <= 0) return;
    if (repeat == 193) { t = fmodf(t, (float)duration); if (t < 0) t += duration; } else { if (t < 0) t = 0; if (t > duration) t = (float)duration; }
    if (t <= times[a]) {
        if (repeat == 193 && times[a] > 0 && b > a) { float span = (float)(duration - times[b] + times[a]); float u = span > 0 ? (t + duration - times[b]) / span : 0.0f; g_kmix(vals + b * nc, vals + a * nc, u, out, nc, interp); return; }
        memcpy(out, vals + a * nc, nc * sizeof(float)); return;
    }
    if (t >= times[b]) {
        if (repeat == 193 && b > a) { float span = (float)(duration - times[b] + times[a]); float u = span > 0 ? (t - times[b]) / span : 0.0f; g_kmix(vals + b * nc, vals + a * nc, u, out, nc, interp); return; }
        memcpy(out, vals + b * nc, nc * sizeof(float)); return;
    }
    int i = a; while (i + 1 < b && times[i + 1] <= t) i++;
    int dt = times[i + 1] - times[i]; float u = dt > 0 ? (t - times[i]) / dt : 0.0f;
    if (interp == 180) { memcpy(out, vals + i * nc, nc * sizeof(float)); return; }
    g_kmix(vals + i * nc, vals + (i + 1) * nc, u, out, nc, interp);
}
#ifndef G_HOST
#define FARR(r) ((float *)(OW(r) + 2))
static void n3_mul(slot_t *a) { if (!a[0] || !a[1] || ALEN(a[0]) < 16 || ALEN(a[1]) < 16) return; g_mul(FARR(a[0]), FARR(a[1])); }
static void n3_aff(slot_t *a) { if (!a[0] || !a[1] || ALEN(a[0]) < 12 || ALEN(a[1]) < 12) return; g_aff(FARR(a[0]), FARR(a[1])); }
static void n3_transl(slot_t *a) { if (!a[0] || ALEN(a[0]) < 16) return; g_transl(FARR(a[0]), b2f(a[1]), b2f(a[2]), b2f(a[3])); }
static void n3_scale(slot_t *a) { if (!a[0] || ALEN(a[0]) < 16) return; g_scale(FARR(a[0]), b2f(a[1]), b2f(a[2]), b2f(a[3])); }
static void n3_rot(slot_t *a) { if (!a[0] || ALEN(a[0]) < 16) { a[0] = 1; return; } a[0] = g_rot(FARR(a[0]), b2f(a[1]), b2f(a[2]), b2f(a[3]), b2f(a[4])); }
static void n3_kfs(slot_t *a) {
    if (!a[0] || !a[1] || !a[2] || a[3] <= 0 || a[7] < 0 || a[8] < a[7]) return;
    if (a[8] >= ALEN(a[0]) || (int64_t)(a[8] + 1) * a[3] > ALEN(a[1]) || a[3] > ALEN(a[2])) return;
    g_kfs((const int32_t *)(OW(a[0]) + 2), FARR(a[1]), FARR(a[2]), a[3], a[4], a[5], a[6], a[7], a[8], b2f(a[9]));
}
#endif

void m3g_reset(void) {
    if (cap_f) { fclose(cap_f); cap_f = NULL; }
    cap_state = cap_n = cap_nid = cap_stopreq = cap_frames = cap_cnt = 0;
    free(lr_pix); lr_pix = NULL;
    lr_rpix = NULL; /* borrows Java heap ARR16(a[0]); never free() */
    free(lr_dep); lr_dep = NULL;
    lr_on = lr_init = lr_sw = lr_sh = lr_rstride = lr_rh = 0;
    lut_key = -1;
    C_pix = NULL; C_depth = NULL; C_tex = NULL; C_texA = NULL; C_mask = NULL;
    if (!g_jh_on) { free(g_tv); }
    g_tv = NULL; g_pv = NULL; g_pvok = NULL; g_cap = 0;
    g_jh = 0; g_jh_on = 0;
    st_calls = st_ms = st_px = st_spans = 0; pf_n3_ms = 0;
    m3d_fixed = 0; C_fast = 0; C_wshift = 0;
    C_stride = C_cx0 = C_cy0 = C_cx1 = C_cy1 = 0;
    C_vx = C_vy = C_vw = C_vh = C_dn = C_df = 0;
    C_blend = C_athr = C_ztest = C_zwrite = C_cwrite = C_cull = C_wind = C_persp = C_func = 0;
    C_tw = C_th = C_wrapS = C_wrapT = C_bcol = C_wm = C_hm = C_wsh = 0;
    memset(pcf, 0, sizeof pcf); npcf = 0;
    memset(m3d_stamp, 0, sizeof m3d_stamp); memset(m3d_pstamp, 0, sizeof m3d_pstamp); m3d_gen = 0; m3d_cache_mode = -1;
    memset(cap_ids, 0, sizeof cap_ids);
    memset(cap_hash, 0, sizeof cap_hash);
}

struct { const char *key; native_fn fn; } m3g_natives[] = {
    { "javax/microedition/m3g/N3.opt(I)I", n3_opt },
    { "javax/microedition/m3g/N3.lrbind([SIIIIII)I", n3_lrbind },
    { "javax/microedition/m3g/N3.lrrelease()V", n3_lrrelease },
    { "javax/microedition/m3g/N3.mul([F[F)V", n3_mul },
    { "javax/microedition/m3g/N3.aff([F[F)V", n3_aff },
    { "javax/microedition/m3g/N3.transl([FFFF)V", n3_transl },
    { "javax/microedition/m3g/N3.scale([FFFF)V", n3_scale },
    { "javax/microedition/m3g/N3.rot([FFFFF)I", n3_rot },
    { "javax/microedition/m3g/N3.kfs([I[F[FIIIIIIF)V", n3_kfs },
    { "javax/microedition/m3g/Image2D.cv([S[B[BIIIIII)V", i2d_cv },
    { "com/nokia/mid/ui/DirectUtils$DG.dpx([B[B[IIIIIIII)V", m3d_dpx },
    { "com/nokia/mid/m3d/M3D.optf()I", m3d_optf },
    { "com/nokia/mid/m3d/M3D.imul([I[I)V", m3d_imul },
    { "com/nokia/mid/m3d/M3D.itransl([IIII)V", m3d_itransl },
    { "com/nokia/mid/m3d/M3D.iscal([IIII)V", m3d_iscal },
    { "com/nokia/mid/m3d/M3D.irot([IIIII)V", m3d_irot },
    { "com/nokia/mid/m3d/M3D.ifrus([IIIIIII)V", m3d_ifrus },
    { "com/nokia/mid/m3d/M3D.drawtrisi([I[I[I[B[B[B[I[I[I)V", m3d_drawtrisi },
    { "com/nokia/mid/m3d/M3D.mulm([F[F)V", m3d_mulm },
    { "com/nokia/mid/m3d/M3D.transl([FFFF)V", m3d_transl },
    { "com/nokia/mid/m3d/M3D.scal([FFFF)V", m3d_scal },
    { "com/nokia/mid/m3d/M3D.drawtris([I[I[I[B[B[B[F[F[I)V", m3d_drawtris },
    { "com/nokia/mid/m3d/M3D.rast([I[III[F[F[FI[IIIIIIII)V", m3d_rast },
    { "javax/microedition/m3g/N3.clear([S[SIIIIIIII)V", n3_clear },
    { "javax/microedition/m3g/N3.bg([SIIIIIIIII[S[BIIIIIIII)V", n3_bg },
    { "javax/microedition/m3g/N3.render([S[S[I[F[S[B[B[S[B[S[B[I[I)V", n3_render },
    { NULL, NULL }
};
