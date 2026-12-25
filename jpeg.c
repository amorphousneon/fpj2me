/* Baseline (sequential Huffman, 8-bit) JPEG decoder for fpj2me. Public domain.
   Output is RGB565. Supports grayscale and YCbCr with 1x1, 2x1, 1x2 and 2x2 luma sampling, restart intervals.
   Progressive, arithmetic-coded and 4-component (CMYK) files are rejected. */
#include <stdint.h>
#include "vm.h"
#include <string.h>

typedef struct { uint8_t bits[17], val[256]; int mincode[17], maxcode[17], valptr[17]; int ok; } JHuff;
typedef struct {
    const uint8_t *d; int len, pos;
    uint32_t bitbuf; int bitcnt, hitmarker;
    int w, h, ncomp, hmax, vmax, ri;
    struct { int id, h, v, tq, td, ta, pred; } c[3];
    int16_t unused_q;            /* kept compact */
    uint16_t q[4][64];           /* quantisation tables in zigzag order */
    JHuff dc[4], ac[4];
    uint8_t cb[3][16 * 16];      /* decoded samples of the current MCU, per component */
} Jpg;

static const uint8_t zz[64] = {
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };
/* C[u][x] = round(2048 * cu/2 * cos((2x+1) u pi / 16)), cu = 1/sqrt(2) for u = 0 */
static const int16_t IC[8][8] = {
    { 724, 724, 724, 724, 724, 724, 724, 724 }, { 1004, 851, 569, 200, -200, -569, -851, -1004 },
    { 946, 392, -392, -946, -946, -392, 392, 946 }, { 851, -200, -1004, -569, 569, 1004, 200, -851 },
    { 724, -724, -724, 724, 724, -724, -724, 724 }, { 569, -1004, 200, 851, -851, -200, 1004, -569 },
    { 392, -946, 946, -392, -392, 946, -946, 392 }, { 200, -569, 851, -1004, 1004, -851, 569, -200 } };

static int u16(const uint8_t *p) { return p[0] << 8 | p[1]; }

static int build_huff(JHuff *h) {
    int code = 0, k = 0;
    for (int l = 1; l <= 16; l++) {
        h->mincode[l] = code; h->valptr[l] = k; code += h->bits[l]; k += h->bits[l];
        h->maxcode[l] = h->bits[l] ? code - 1 : -1;
        if (code > (1 << l)) return 0;
        code <<= 1;
    }
    h->ok = 1;
    return 1;
}

/* Reads the headers up to and including SOS. Returns 1 when a decodable scan follows (j->pos is at the entropy data),
   or 0. With only_size set it stops at the frame header. */
static int parse(Jpg *j, int only_size) {
    const uint8_t *d = j->d; int n = j->len, p = 2;
    int have_sof = 0;
    if (n < 4 || d[0] != 0xff || d[1] != 0xd8) return 0;
    for (;;) {
        while (p < n && d[p] != 0xff) p++;
        while (p < n && d[p] == 0xff) p++;
        if (p >= n) return 0;
        int m = d[p++];
        if (m == 0xd8 || m == 0x01 || (m >= 0xd0 && m <= 0xd7)) continue;
        if (m == 0xd9) return 0;
        if (p + 2 > n) return 0;
        int L = u16(d + p); if (L < 2 || p + L > n) return 0;
        const uint8_t *s = d + p + 2; int sl = L - 2;
        switch (m) {
        case 0xdb:
            while (sl > 0) {
                int pq = s[0] >> 4, tq = s[0] & 15; s++; sl--;
                if (tq > 3 || pq > 1 || sl < 64 * (pq + 1)) return 0;
                for (int i = 0; i < 64; i++) { j->q[tq][i] = pq ? (uint16_t)u16(s + 2 * i) : (uint16_t)s[i]; }
                s += 64 * (pq + 1); sl -= 64 * (pq + 1);
            }
            break;
        case 0xc4:
            while (sl >= 17) {
                int tc = s[0] >> 4, th = s[0] & 15; JHuff *h;
                if (th > 3 || tc > 1) return 0;
                h = tc ? &j->ac[th] : &j->dc[th];
                int tot = 0; h->bits[0] = 0;
                for (int i = 1; i <= 16; i++) { h->bits[i] = s[i]; tot += s[i]; }
                if (tot > 256 || sl < 17 + tot) return 0;
                memcpy(h->val, s + 17, tot);
                if (!build_huff(h)) return 0;
                s += 17 + tot; sl -= 17 + tot;
            }
            break;
        case 0xc0: case 0xc1: {
            if (sl < 6 || s[0] != 8) return 0;
            j->h = u16(s + 1); j->w = u16(s + 3); j->ncomp = s[5];
            if (j->w <= 0 || j->h <= 0 || (j->ncomp != 1 && j->ncomp != 3) || sl < 6 + 3 * j->ncomp) return 0;
            j->hmax = j->vmax = 1;
            for (int i = 0; i < j->ncomp; i++) {
                j->c[i].id = s[6 + 3 * i]; j->c[i].h = s[7 + 3 * i] >> 4; j->c[i].v = s[7 + 3 * i] & 15; j->c[i].tq = s[8 + 3 * i] & 3;
                if (j->c[i].h < 1 || j->c[i].h > 2 || j->c[i].v < 1 || j->c[i].v > 2) return 0;
                if (j->c[i].h > j->hmax) j->hmax = j->c[i].h;
                if (j->c[i].v > j->vmax) j->vmax = j->c[i].v;
            }
            if (j->ncomp == 3 && (j->c[1].h != 1 || j->c[1].v != 1 || j->c[2].h != 1 || j->c[2].v != 1)) return 0;
            if (j->ncomp == 1) { j->c[0].h = j->c[0].v = j->hmax = j->vmax = 1; }
            have_sof = 1;
            if (only_size) return 1;
            break; }
        case 0xc2: case 0xc3: case 0xc5: case 0xc6: case 0xc7: case 0xc9: case 0xca: case 0xcb: case 0xcd: case 0xce: case 0xcf:
            return 0;   /* progressive, lossless, arithmetic */
        case 0xdd: if (sl < 2) return 0; j->ri = u16(s); break;
        case 0xda: {
            if (!have_sof || sl < 1 || s[0] != j->ncomp || sl < 1 + 2 * j->ncomp + 3) return 0;
            for (int i = 0; i < j->ncomp; i++) {
                int id = s[1 + 2 * i], k;
                for (k = 0; k < j->ncomp; k++) if (j->c[k].id == id) break;
                if (k == j->ncomp) return 0;
                j->c[k].td = s[2 + 2 * i] >> 4 & 3; j->c[k].ta = s[2 + 2 * i] & 3;
            }
            if (s[1 + 2 * j->ncomp] != 0 || s[2 + 2 * j->ncomp] != 63 || s[3 + 2 * j->ncomp] != 0) return 0;
            j->pos = p + L;
            return 1; }
        default: break;
        }
        p += L;
    }
}

int jpeg_info(const uint8_t *d, int len, int *w, int *h) {
    if (!d || len < 4 || !plat_can_alloc(sizeof(Jpg) + 256)) return 0;
    Jpg *j = malloc(sizeof(Jpg)); if (!j) return 0;
    memset(j, 0, sizeof *j); j->d = d; j->len = len;
    int ok = parse(j, 1) && j->w <= 4096 && j->h <= 4096;
    if (ok) { *w = j->w; *h = j->h; }
    free(j);
    return ok;
}

static int getbit(Jpg *j) {
    if (j->bitcnt == 0) {
        int b = 0;
        if (!j->hitmarker && j->pos < j->len) {
            b = j->d[j->pos];
            if (b == 0xff) {
                int n = j->pos + 1 < j->len ? j->d[j->pos + 1] : 0xd9;
                if (n == 0) j->pos += 2; else { j->hitmarker = 1; b = 0; }
            } else j->pos++;
        } else j->hitmarker = 1;
        j->bitbuf = b; j->bitcnt = 8;
    }
    j->bitcnt--;
    return (j->bitbuf >> j->bitcnt) & 1;
}
static int receive(Jpg *j, int n) { int v = 0; while (n--) v = v << 1 | getbit(j); return v; }
static int extend(int v, int n) { return v < (1 << (n - 1)) ? v - (1 << n) + 1 : v; }
static int huff(Jpg *j, const JHuff *h) {
    int code = 0;
    for (int l = 1; l <= 16; l++) {
        code = code << 1 | getbit(j);
        if (h->maxcode[l] >= 0 && code <= h->maxcode[l] && code >= h->mincode[l]) return h->val[h->valptr[l] + code - h->mincode[l]];
    }
    return -1;
}
static inline int clamp8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

/* decodes one block, dequantises and does the inverse DCT into out (row stride "stride") */
static int block(Jpg *j, int ci, uint8_t *out, int stride) {
    int32_t F[64], t[64]; uint16_t *q = j->q[j->c[ci].tq];
    memset(F, 0, sizeof F);
    int s = huff(j, &j->dc[j->c[ci].td]);
    if (s < 0 || s > 11) return 0;
    int diff = s ? extend(receive(j, s), s) : 0;
    int64_t npred = (int64_t)j->c[ci].pred + diff;
    if (npred > 32767) npred = 32767; else if (npred < -32768) npred = -32768;
    j->c[ci].pred = (int)npred;
    { int64_t dc = npred * (int64_t)q[0]; F[0] = dc > 2047 ? 2047 : dc < -2047 ? -2047 : (int32_t)dc; }
    for (int k = 1; k < 64;) {
        int rs = huff(j, &j->ac[j->c[ci].ta]);
        if (rs < 0) return 0;
        int sz = rs & 15, r = rs >> 4;
        if (sz == 0) { if (r == 15) { k += 16; continue; } break; }
        k += r; if (k > 63) return 0;
        int64_t ac = (int64_t)extend(receive(j, sz), sz) * (int64_t)q[k];
        F[zz[k]] = ac > 2047 ? 2047 : ac < -2047 ? -2047 : (int32_t)ac;
        k++;
    }
    for (int i = 0; i < 64; i++) { if (F[i] > 2047) F[i] = 2047; else if (F[i] < -2047) F[i] = -2047; }
    for (int v = 0; v < 8; v++)            /* rows: sum over u */
        for (int x = 0; x < 8; x++) {
            int32_t a = 0;
            for (int u = 0; u < 8; u++) a += F[v * 8 + u] * IC[u][x];
            t[v * 8 + x] = a >> 7;
        }
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            int32_t a = 0;
            for (int v = 0; v < 8; v++) a += t[v * 8 + x] * IC[v][y];
            out[y * stride + x] = (uint8_t)clamp8(((a + (1 << 14)) >> 15) + 128);
        }
    return 1;
}

int jpeg_decode(const uint8_t *d, int len, uint16_t *pix, int w, int h) {
    if (!d || !pix || len < 4 || !plat_can_alloc(sizeof(Jpg) + 256)) return 0;
    Jpg *j = malloc(sizeof(Jpg)); int ok = 0;
    if (!j) return 0;
    memset(j, 0, sizeof *j); j->d = d; j->len = len;
    if (!parse(j, 0) || j->w != w || j->h != h) goto done;
    for (int i = 0; i < j->ncomp; i++) if (!j->dc[j->c[i].td].ok || !j->ac[j->c[i].ta].ok) goto done;
    {
        int mw = 8 * j->hmax, mh = 8 * j->vmax, mcux = (w + mw - 1) / mw, mcuy = (h + mh - 1) / mh, cnt = 0;
        for (int my = 0; my < mcuy; my++)
            for (int mx = 0; mx < mcux; mx++) {
                if (j->ri && cnt && cnt % j->ri == 0) {           /* restart marker */
                    j->bitcnt = 0; j->hitmarker = 0;
                    while (j->pos + 1 < j->len && !(j->d[j->pos] == 0xff && j->d[j->pos + 1] >= 0xd0 && j->d[j->pos + 1] <= 0xd7)) j->pos++;
                    if (j->pos + 1 >= j->len) goto done;
                    j->pos += 2;
                    for (int i = 0; i < 3; i++) j->c[i].pred = 0;
                }
                cnt++;
                for (int i = 0; i < j->ncomp; i++) {
                    int bw = 8 * j->c[i].h;
                    for (int v = 0; v < j->c[i].v; v++)
                        for (int hh = 0; hh < j->c[i].h; hh++)
                            if (!block(j, i, j->cb[i] + v * 8 * bw + hh * 8, bw)) goto done;
                }
                for (int py = 0; py < mh; py++) {
                    int y = my * mh + py; if (y >= h) break;
                    for (int px = 0; px < mw; px++) {
                        int x = mx * mw + px; if (x >= w) break;
                        int yy = j->cb[0][(py * j->c[0].v / j->vmax) * 8 * j->c[0].h + px * j->c[0].h / j->hmax];
                        int r, g, b;
                        if (j->ncomp == 1) r = g = b = yy;
                        else {
                            int cx = px * j->c[1].h / j->hmax, cy = py * j->c[1].v / j->vmax;
                            int cb = j->cb[1][cy * 8 + cx] - 128, cr = j->cb[2][cy * 8 + cx] - 128;
                            r = clamp8(yy + ((91881 * cr + 32768) >> 16));
                            g = clamp8(yy - ((22554 * cb + 46802 * cr + 32768) >> 16));
                            b = clamp8(yy + ((116130 * cb + 32768) >> 16));
                        }
                        pix[y * w + x] = (uint16_t)(((r << 8) & 0xf800) | ((g << 3) & 0x07e0) | (b >> 3));
                    }
                }
            }
        ok = 1;
    }
done:
    free(j);
    return ok;
}
