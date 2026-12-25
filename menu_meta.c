/*
 * fpj2me unified — menu_meta.c : lightweight JAR/JAD manifest parser and
 * on-demand 12x12 PNG icon loader for fp_menu.
 *
 * Strictly opens and immediately closes every temporary FILE* handle so
 * launching a game afterward never exhausts the file handle pool.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu_meta.h"

/* Provided by res.c and lcdui.c (both linked into part2 and host tests). */
int res_inflate(const uint8_t *in, uint32_t inlen, uint8_t *out, uint32_t outlen);
int gfx_png_decode_icon(const uint8_t *d, uint32_t len,
                        uint16_t *out_rgb, uint16_t *out_mask, int sz);
int plat_can_alloc(size_t n);

static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int ci_eq_n(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned ca = (unsigned char)a[i], cb = (unsigned char)b[i];
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return 0;
    }
    return 1;
}

static int ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        unsigned ca = (unsigned char)*a++, cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return 0;
    }
    return *a == 0 && *b == 0;
}

static void trim_copy(const char *src, size_t len, char *out, int out_sz) {
    if (!out || out_sz <= 0) return;
    while (len > 0 && (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n')) { src++; len--; }
    while (len > 0 && (src[len - 1] == ' ' || src[len - 1] == '\t' || src[len - 1] == '\r' || src[len - 1] == '\n')) len--;
    if (len >= (size_t)out_sz) len = (size_t)(out_sz - 1);
    memcpy(out, src, len);
    out[len] = 0;
}

static void normalize_icon_path(char *path) {
    if (!path || !path[0]) return;
    char *s = path;
    while (*s == ' ' || *s == '\t' || *s == '/') s++;
    if (s != path) memmove(path, s, strlen(s) + 1);
}

static void parse_midlet1_line(const char *val, size_t len,
                               char *name_out, int name_sz,
                               char *icon_out, int icon_sz) {
    /* Format: <name>, <icon>, <class> */
    const char *p = val, *end = val + len;
    const char *c1 = memchr(p, ',', (size_t)(end - p));
    size_t nlen = c1 ? (size_t)(c1 - p) : (size_t)(end - p);
    if (name_out && !name_out[0]) trim_copy(p, nlen, name_out, name_sz);
    if (c1 && icon_out && !icon_out[0]) {
        const char *q = c1 + 1;
        const char *c2 = memchr(q, ',', (size_t)(end - q));
        size_t ilen = c2 ? (size_t)(c2 - q) : (size_t)(end - q);
        trim_copy(q, ilen, icon_out, icon_sz);
        normalize_icon_path(icon_out);
    }
}

static void handle_kv_line(const char *line, size_t len,
                           char *m_name, int name_sz,
                           char *m_icon, int icon_sz,
                           char *m1_name, int m1_name_sz,
                           char *m1_icon, int m1_icon_sz) {
    while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n')) len--;
    const char *colon = memchr(line, ':', len);
    if (!colon) return;
    size_t klen = (size_t)(colon - line);
    const char *val = colon + 1;
    size_t vlen = len - klen - 1;
    while (klen > 0 && (line[klen - 1] == ' ' || line[klen - 1] == '\t')) klen--;
    if (klen == 11 && ci_eq_n(line, "MIDlet-Name", 11)) {
        trim_copy(val, vlen, m_name, name_sz);
    } else if (klen == 11 && ci_eq_n(line, "MIDlet-Icon", 11)) {
        trim_copy(val, vlen, m_icon, icon_sz);
        normalize_icon_path(m_icon);
    } else if (klen == 8 && ci_eq_n(line, "MIDlet-1", 8)) {
        parse_midlet1_line(val, vlen, m1_name, m1_name_sz, m1_icon, m1_icon_sz);
    }
}

int menu_meta_parse_buf(const char *buf, uint32_t len,
                        char *title_out, int title_sz,
                        char *icon_out, int icon_sz) {
    if (!buf || !len) return 0;
    if (title_out && title_sz > 0) title_out[0] = 0;
    if (icon_out && icon_sz > 0) icon_out[0] = 0;

    char m_name[64] = {0}, m_icon[64] = {0};
    char m1_name[64] = {0}, m1_icon[64] = {0};
    char cur[512];
    size_t cur_len = 0;

    uint32_t i = 0;
    /* Skip UTF-8 BOM if present */
    if (len >= 3 && (uint8_t)buf[0] == 0xEF && (uint8_t)buf[1] == 0xBB && (uint8_t)buf[2] == 0xBF) i = 3;

    while (i < len) {
        uint32_t ls = i;
        while (i < len && buf[i] != '\n' && buf[i] != '\r') i++;
        uint32_t ll = i - ls;
        if (i < len && buf[i] == '\r') i++;
        if (i < len && buf[i] == '\n') i++;

        if (ll > 0 && buf[ls] == ' ') {
            /* RFC-style folded continuation line: append without the single leading space */
            const char *cont = buf + ls + 1;
            size_t clen = ll - 1;
            if (cur_len + clen >= sizeof cur) clen = sizeof cur - 1 - cur_len;
            if (clen > 0) { memcpy(cur + cur_len, cont, clen); cur_len += clen; cur[cur_len] = 0; }
        } else {
            if (cur_len > 0) {
                handle_kv_line(cur, cur_len, m_name, (int)sizeof m_name, m_icon, (int)sizeof m_icon,
                               m1_name, (int)sizeof m1_name, m1_icon, (int)sizeof m1_icon);
                cur_len = 0;
            }
            if (ll > 0) {
                size_t copy = ll >= sizeof cur ? sizeof cur - 1 : ll;
                memcpy(cur, buf + ls, copy);
                cur_len = copy;
                cur[cur_len] = 0;
            }
        }
    }
    if (cur_len > 0) {
        handle_kv_line(cur, cur_len, m_name, (int)sizeof m_name, m_icon, (int)sizeof m_icon,
                       m1_name, (int)sizeof m1_name, m1_icon, (int)sizeof m1_icon);
    }

    if (title_out && title_sz > 0) {
        const char *pick = m_name[0] ? m_name : (m1_name[0] ? m1_name : NULL);
        if (pick) trim_copy(pick, strlen(pick), title_out, title_sz);
    }
    if (icon_out && icon_sz > 0) {
        const char *pick = m_icon[0] ? m_icon : (m1_icon[0] ? m1_icon : NULL);
        if (pick) trim_copy(pick, strlen(pick), icon_out, icon_sz);
    }
    return (title_out && title_out[0]) || (icon_out && icon_out[0]);
}

/* Read one named entry from a JAR/ZIP file without caching the central dir.
 * Case-insensitive match after stripping leading '/'. Always closes f. */
static uint8_t *zip_read_entry(const char *jar_path, const char *entry_name,
                               uint32_t max_bytes, uint32_t *out_len) {
    if (!jar_path || !entry_name || !entry_name[0]) return NULL;
    while (*entry_name == '/') entry_name++;
    if (!*entry_name) return NULL;

    FILE *f = fopen(jar_path, "rb");
    if (!f) return NULL;

    uint8_t *tail_buf = NULL, *cd = NULL, *comp = NULL, *out = NULL;
    if (fseek(f, 0, SEEK_END) != 0) goto fail;
    long fsize = ftell(f);
    if (fsize < 22) goto fail;
    long tail = fsize < 65558 ? fsize : 65558;
    if (!plat_can_alloc((size_t)tail + 1024u)) goto fail;
    tail_buf = malloc((size_t)tail);
    if (!tail_buf) goto fail;
    if (fseek(f, fsize - tail, SEEK_SET) != 0) goto fail;
    if (fread(tail_buf, 1, (size_t)tail, f) != (size_t)tail) goto fail;

    long e = tail - 22;
    while (e >= 0 && rd32le(tail_buf + e) != 0x06054b50u) e--;
    if (e < 0) goto fail;
    uint16_t nent = rd16le(tail_buf + e + 10);
    uint32_t csz = rd32le(tail_buf + e + 12);
    uint32_t coff = rd32le(tail_buf + e + 16);
    free(tail_buf); tail_buf = NULL;

    if (csz == 0 || csz > 262144u || !plat_can_alloc(csz + 1024u)) goto fail;
    cd = malloc(csz);
    if (!cd) goto fail;
    if (fseek(f, (long)coff, SEEK_SET) != 0) goto fail;
    if (fread(cd, 1, csz, f) != csz) goto fail;

    uint32_t p = 0;
    int found = 0;
    uint16_t method = 0;
    uint32_t csize = 0, usize = 0, lhoff = 0;
    char nm[256];

    for (uint16_t k = 0; k < nent && p + 46 <= csz; k++) {
        if (rd32le(cd + p) != 0x02014b50u) break;
        uint16_t nl = rd16le(cd + p + 28);
        uint16_t el = rd16le(cd + p + 30);
        uint16_t cl = rd16le(cd + p + 32);
        if (p + 46 + nl > csz) break;
        if (nl < sizeof nm) {
            memcpy(nm, cd + p + 46, nl);
            nm[nl] = 0;
            const char *np = nm;
            while (*np == '/') np++;
            if (ci_eq(np, entry_name)) {
                method = rd16le(cd + p + 10);
                csize = rd32le(cd + p + 20);
                usize = rd32le(cd + p + 24);
                lhoff = rd32le(cd + p + 42);
                found = 1;
                break;
            }
        }
        p += 46u + nl + el + cl;
    }
    free(cd); cd = NULL;
    if (!found || usize == 0 || usize > max_bytes || (method != 0 && method != 8)) goto fail;

    uint8_t lh[30];
    if (fseek(f, (long)lhoff, SEEK_SET) != 0) goto fail;
    if (fread(lh, 1, 30, f) != 30 || rd32le(lh) != 0x04034b50u) goto fail;
    uint32_t doff = lhoff + 30u + rd16le(lh + 26) + rd16le(lh + 28);
    if (fseek(f, (long)doff, SEEK_SET) != 0) goto fail;

    if (!plat_can_alloc(usize + (method == 8 ? csize : 0) + 1024u)) goto fail;
    out = malloc(usize + 1u);
    if (!out) goto fail;
    if (method == 0) {
        if (fread(out, 1, usize, f) != usize) goto fail;
    } else {
        if (csize == 0 || csize > max_bytes * 2u) goto fail;
        comp = malloc(csize);
        if (!comp) goto fail;
        if (fread(comp, 1, csize, f) != csize) goto fail;
        if (res_inflate(comp, csize, out, usize) != 0) goto fail;
        free(comp); comp = NULL;
    }
    out[usize] = 0;
    if (out_len) *out_len = usize;
    fclose(f);
    return out;

fail:
    free(tail_buf);
    free(cd);
    free(comp);
    free(out);
    fclose(f);
    return NULL;
}

static int try_read_jad(const char *jar_path, char *title_out, int title_sz,
                        char *icon_out, int icon_sz) {
    size_t len = strlen(jar_path);
    if (len < 5 || len >= 250) return 0;
    const char *ext = jar_path + len - 4;
    if (ext[0] != '.' || ((ext[1] | 32) != 'j') || ((ext[2] | 32) != 'a') || ((ext[3] | 32) != 'r'))
        return 0;
    char jad[256];
    memcpy(jad, jar_path, len + 1);
    static const char *exts[2] = { ".jad", ".JAD" };
    for (int e = 0; e < 2; e++) {
        memcpy(jad + len - 4, exts[e], 5);
        FILE *f = fopen(jad, "rb");
        if (!f) continue;
        if (fseek(f, 0, SEEK_END) != 0) { fclose(f); continue; }
        long sz = ftell(f);
        if (sz <= 0 || sz > 16384) { fclose(f); continue; }
        if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); continue; }
        if (!plat_can_alloc((size_t)sz + 512u)) { fclose(f); continue; }
        char *buf = malloc((size_t)sz + 1u);
        if (!buf) { fclose(f); continue; }
        size_t got = fread(buf, 1, (size_t)sz, f);
        fclose(f);
        if (got == (size_t)sz) {
            buf[sz] = 0;
            int ok = menu_meta_parse_buf(buf, (uint32_t)sz, title_out, title_sz, icon_out, icon_sz);
            free(buf);
            if (ok) return 1;
        } else {
            free(buf);
        }
    }
    return 0;
}

int menu_meta_read(const char *jar_path,
                   char *title_out, int title_sz,
                   char *icon_out, int icon_sz) {
    if (title_out && title_sz > 0) title_out[0] = 0;
    if (icon_out && icon_sz > 0) icon_out[0] = 0;
    if (!jar_path || !jar_path[0]) return 0;

    /* Prefer sidecar .jad if present (fast, no zip seek), and fall back to MANIFEST.MF */
    char jt[64] = {0}, ji[64] = {0};
    try_read_jad(jar_path, jt, (int)sizeof jt, ji, (int)sizeof ji);

    if (!jt[0] || !ji[0]) {
        uint32_t mlen = 0;
        uint8_t *mf = zip_read_entry(jar_path, "META-INF/MANIFEST.MF", 32768u, &mlen);
        if (mf) {
            char mt[64] = {0}, mi[64] = {0};
            menu_meta_parse_buf((const char *)mf, mlen, mt, (int)sizeof mt, mi, (int)sizeof mi);
            free(mf);
            if (!jt[0] && mt[0]) trim_copy(mt, strlen(mt), jt, (int)sizeof jt);
            if (!ji[0] && mi[0]) trim_copy(mi, strlen(mi), ji, (int)sizeof ji);
        }
    }

    if (title_out && title_sz > 0 && jt[0]) trim_copy(jt, strlen(jt), title_out, title_sz);
    if (icon_out && icon_sz > 0 && ji[0]) trim_copy(ji, strlen(ji), icon_out, icon_sz);
    return (title_out && title_out[0]) || (icon_out && icon_out[0]);
}

int menu_meta_load_icon(const char *jar_path, const char *icon_path,
                        uint16_t *out_rgb, uint16_t *out_mask, int sz) {
    if (!jar_path || !icon_path || !icon_path[0] || !out_rgb || !out_mask) return 0;
    uint32_t len = 0;
    uint8_t *png = zip_read_entry(jar_path, icon_path, 65536u, &len);
    if (!png) return 0;
    int ok = gfx_png_decode_icon(png, len, out_rgb, out_mask, sz);
    free(png);
    return ok;
}
