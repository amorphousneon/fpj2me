/* res.c - resource sources: directories and .jar (zip) files, with a small inflate. */
#include "vm.h"

/* ---------------------------------------------------------------- inflate */
typedef struct {
    const uint8_t *in; uint32_t inlen, inpos; uint32_t bitbuf; int bitcnt;
    uint8_t *out; uint32_t outlen, outpos; int err;
    FILE *f; uint32_t remain; uint8_t fbuf[2048];   /* streaming input (f != NULL) */
} Inf;
static int refill(Inf *s) {
    if (!s->f || !s->remain) return 0;
    uint32_t n = s->remain < sizeof s->fbuf ? s->remain : (uint32_t)sizeof s->fbuf;
    if (fread(s->fbuf, 1, n, s->f) != n) return 0;
    s->remain -= n; s->in = s->fbuf; s->inlen = n; s->inpos = 0;
    return 1;
}
typedef struct { uint16_t count[16], symbol[288]; } Huff;

static int getbits(Inf *s, int need) {
    uint32_t v = s->bitbuf;
    while (s->bitcnt < need) {
        if (s->inpos >= s->inlen && !refill(s)) { s->err = 1; return 0; }
        v |= (uint32_t)s->in[s->inpos++] << s->bitcnt;
        s->bitcnt += 8;
    }
    s->bitbuf = v >> need; s->bitcnt -= need;
    return (int)(v & ((1u << need) - 1));
}
static int decode(Inf *s, const Huff *h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; len++) {
        code |= getbits(s, 1);
        if (s->err) return -1;
        int count = h->count[len];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count; first += count; first <<= 1; code <<= 1;
    }
    return -1;
}
static int construct(Huff *h, const uint8_t *length, int n) {
    int offs[16], left = 1;
    for (int i = 0; i <= 15; i++) h->count[i] = 0;
    for (int i = 0; i < n; i++) h->count[length[i]]++;
    if (h->count[0] == n) return 0;
    for (int len = 1; len <= 15; len++) { left <<= 1; left -= h->count[len]; if (left < 0) return left; }
    offs[1] = 0;
    for (int len = 1; len < 15; len++) offs[len + 1] = offs[len] + h->count[len];
    for (int i = 0; i < n; i++) if (length[i]) h->symbol[offs[length[i]]++] = (uint16_t)i;
    return left;
}
static const uint16_t lbase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
static const uint16_t lext[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
static const uint16_t dbase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
static const uint16_t dext[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };

static int codes(Inf *s, const Huff *lc, const Huff *dc) {
    for (;;) {
        int sym = decode(s, lc);
        if (sym < 0) return -1;
        if (sym < 256) {
            if (s->outpos >= s->outlen) return -1;
            s->out[s->outpos++] = (uint8_t)sym;
        } else if (sym == 256) return 0;
        else {
            sym -= 257;
            if (sym >= 29) return -1;
            int len = lbase[sym] + getbits(s, lext[sym]);
            int ds = decode(s, dc);
            if (ds < 0 || ds >= 30) return -1;
            uint32_t dist = dbase[ds] + getbits(s, dext[ds]);
            if (s->err || dist > s->outpos || (uint32_t)len > s->outlen - s->outpos) return -1;
            while (len--) { s->out[s->outpos] = s->out[s->outpos - dist]; s->outpos++; }
        }
    }
}

static int inflate_core(Inf *sp);
int res_inflate(const uint8_t *in, uint32_t inlen, uint8_t *out, uint32_t outlen) {
    Inf s; memset(&s, 0, sizeof s);
    s.in = in; s.inlen = inlen; s.out = out; s.outlen = outlen;
    return inflate_core(&s);
}
static int inflate_file(FILE *f, uint32_t csize, uint8_t *out, uint32_t outlen) {
    Inf *s = malloc(sizeof *s);
    if (!s) return -1;
    memset(s, 0, sizeof *s);
    s->f = f; s->remain = csize; s->out = out; s->outlen = outlen;
    int r = inflate_core(s);
    free(s);
    return r;
}
static int inflate_core(Inf *s) {
    uint8_t *out = s->out;
    int last;
    Huff lc, dc;
    do {
        last = getbits(s, 1);
        int type = getbits(s, 2);
        if (s->err) return -1;
        if (type == 0) {
            s->bitbuf = 0; s->bitcnt = 0;
            uint32_t len = 0;
            for (int k = 0; k < 4; k++) {
                if (s->inpos >= s->inlen && !refill(s)) return -1;
                if (k < 2) len |= (uint32_t)s->in[s->inpos] << (8 * k);
                s->inpos++;
            }
            if (len > s->outlen - s->outpos) return -1;
            while (len--) {
                if (s->inpos >= s->inlen && !refill(s)) return -1;
                out[s->outpos++] = s->in[s->inpos++];
            }
        } else if (type == 1) {
            uint8_t l[288]; int i;
            for (i = 0; i < 144; i++) l[i] = 8;
            for (; i < 256; i++) l[i] = 9;
            for (; i < 280; i++) l[i] = 7;
            for (; i < 288; i++) l[i] = 8;
            construct(&lc, l, 288);
            for (i = 0; i < 30; i++) l[i] = 5;
            construct(&dc, l, 30);
            if (codes(s, &lc, &dc)) return -1;
        } else if (type == 2) {
            static const uint8_t order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
            uint8_t lengths[320];
            int nlen = getbits(s, 5) + 257, ndist = getbits(s, 5) + 1, ncode = getbits(s, 4) + 4, i;
            if (s->err || nlen > 286 || ndist > 30) return -1;
            for (i = 0; i < 19; i++) lengths[i] = 0;
            for (i = 0; i < ncode; i++) lengths[order[i]] = (uint8_t)getbits(s, 3);
            if (construct(&lc, lengths, 19) != 0) return -1;
            i = 0;
            while (i < nlen + ndist) {
                int sym = decode(s, &lc);
                if (sym < 0) return -1;
                if (sym < 16) lengths[i++] = (uint8_t)sym;
                else {
                    int len = 0, rep;
                    if (sym == 16) { if (i == 0) return -1; len = lengths[i - 1]; rep = 3 + getbits(s, 2); }
                    else if (sym == 17) rep = 3 + getbits(s, 3);
                    else rep = 11 + getbits(s, 7);
                    if (i + rep > nlen + ndist) return -1;
                    while (rep--) lengths[i++] = (uint8_t)len;
                }
            }
            if (lengths[256] == 0) return -1;
            if (construct(&lc, lengths, nlen) < 0) return -1;
            if (construct(&dc, lengths + nlen, ndist) < 0) return -1;
            if (codes(s, &lc, &dc)) return -1;
        } else return -1;
    } while (!last);
    return s->outpos == s->outlen ? 0 : -1;
}

/* ---------------------------------------------------------------- sources */
typedef struct { char *name; uint32_t off, csize, usize; uint8_t method; } JEnt;
typedef struct {
    char *path; int is_jar; FILE *f;
    JEnt *ent; int nent; uint16_t *hash; int hmask;
} Src;
#define MAX_SRC 8
static Src srcs[MAX_SRC];
static int nsrc;

static uint32_t hash_name(const char *s) { uint32_t h = 5381; while (*s) h = h * 33 + (uint8_t)*s++; return h; }
static uint32_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static int open_jar(Src *s) {
    FILE *f = fopen(s->path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    if (size < 22) { fclose(f); return 0; }
    long tail = size < 65557 ? size : 65557;
    if (!plat_can_alloc((size_t)tail + 64)) { fclose(f); return 0; }
    uint8_t *t = malloc((size_t)tail);
    if (!t) { fclose(f); return 0; }
    fseek(f, size - tail, SEEK_SET);
    if (fread(t, 1, (size_t)tail, f) != (size_t)tail) { free(t); fclose(f); return 0; }
    long e = tail - 22;
    while (e >= 0 && rd32(t + e) != 0x06054b50) e--;
    if (e < 0) { free(t); fclose(f); return 0; }
    int n = rd16(t + e + 10);
    uint32_t csz = rd32(t + e + 12), coff = rd32(t + e + 16);
    free(t);
    if ((uint64_t)coff > (uint64_t)size || (uint64_t)csz > (uint64_t)size - coff || coff > (uint32_t)INT32_MAX) { fclose(f); return 0; }
    if (!plat_can_alloc((size_t)csz + 64)) { fclose(f); return 0; }
    uint8_t *cd = malloc(csz ? csz : 1);
    if (!cd) { fclose(f); return 0; }
    if (fseek(f, (long)coff, SEEK_SET) != 0 || (csz && fread(cd, 1, csz, f) != csz)) { free(cd); fclose(f); return 0; }
    int hs = 16; while (hs < n * 2) hs <<= 1;
    if (!plat_can_alloc((size_t)n * sizeof(JEnt) + (size_t)hs * 2 + 256)) { free(cd); fclose(f); return 0; }
    s->ent = calloc((size_t)(n ? n : 1), sizeof(JEnt));
    s->hash = calloc((size_t)hs, 2); s->hmask = hs - 1;
    if (!s->ent || !s->hash) { free(s->ent); free(s->hash); s->ent = NULL; s->hash = NULL; free(cd); fclose(f); return 0; }
    uint32_t p = 0; int k = 0;
    while (k < n && csz - p >= 46 && rd32(cd + p) == 0x02014b50) {
        uint32_t nl = rd16(cd + p + 28), el = rd16(cd + p + 30), cl = rd16(cd + p + 32);
        if (csz - p - 46 < nl || csz - p - 46 - nl < el || csz - p - 46 - nl - el < cl) break;
        JEnt *j = &s->ent[k];
        j->method = (uint8_t)rd16(cd + p + 10);
        j->csize = rd32(cd + p + 20); j->usize = rd32(cd + p + 24); j->off = rd32(cd + p + 42);
        if (!plat_can_alloc(nl + 64)) break;
        j->name = malloc(nl + 1);
        if (!j->name) break;
        memcpy(j->name, cd + p + 46, nl); j->name[nl] = 0;
        uint32_t h = hash_name(j->name) & s->hmask;
        while (s->hash[h]) h = (h + 1) & s->hmask;
        s->hash[h] = (uint16_t)(k + 1);
        k++; p += 46 + nl + el + cl;
    }
    s->nent = k; free(cd);
    s->f = f;
    return 1;
}

int res_add(const char *path) {
    if (nsrc >= MAX_SRC) return 0;
    Src *s = &srcs[nsrc];
    size_t n = strlen(path);
    s->path = malloc(n + 1); memcpy(s->path, path, n + 1);
    s->is_jar = n > 4 && (!strcmp(path + n - 4, ".jar") || !strcmp(path + n - 4, ".zip"));
    if (s->is_jar && !open_jar(s)) { free(s->path); memset(s, 0, sizeof *s); return 0; }
    nsrc++;
    return 1;
}

void res_reset(void) {
    for (int i = 0; i < nsrc; i++) {
        Src *s = &srcs[i];
        if (s->f) fclose(s->f);
        if (s->ent) {
            for (int k = 0; k < s->nent; k++) free(s->ent[k].name);
            free(s->ent);
        }
        free(s->hash);
        free(s->path);
    }
    memset(srcs, 0, sizeof srcs);
    nsrc = 0;
}

void res_init(const char *classpath) {
    char buf[512]; size_t n = strlen(classpath);
    if (n >= sizeof buf) n = sizeof buf - 1;
    memcpy(buf, classpath, n); buf[n] = 0;
    for (char *p = buf; *p;) {
        char *e = p; while (*e && *e != ';') e++;
        int last = !*e; *e = 0;
        if (*p && !res_add(p)) { fprintf(stderr, "fpjvm: cannot open classpath entry '%s'\n", p); }
        if (last) break;
        p = e + 1;
    }
}

/* Look a resource up: returns 1 and fills size, or 0. */
static int res_find(const char *name, Src **ps, JEnt **pj, uint32_t *size) {
    while (*name == '/') name++;
    for (int i = 0; i < nsrc; i++) {
        Src *s = &srcs[i];
        if (!s->is_jar) {
            char path[512];
            snprintf(path, sizeof path, "%s/%s", s->path, name);
            FILE *f = fopen(path, "rb");
            if (!f) continue;
            if (fseek(f, 0, SEEK_END) != 0) { fclose(f); continue; }
            long n = ftell(f); fclose(f);
            if (n < 0 || (uint64_t)n > UINT32_MAX) continue;
            *ps = s; *pj = NULL; *size = (uint32_t)n;
            return 1;
        }
        uint32_t h = hash_name(name) & s->hmask;
        while (s->hash[h]) {
            JEnt *j = &s->ent[s->hash[h] - 1];
            if (!strcmp(j->name, name)) { *ps = s; *pj = j; *size = j->usize; return 1; }
            h = (h + 1) & s->hmask;
        }
    }
    return 0;
}

/* total uncompressed size of the .class files on the classpath: rt = runtime-library jar, app = everything else (sizes the VM metadata) */
void res_class_bytes(uint32_t *rt, uint32_t *app) {
    *rt = *app = 0;
    for (int i = 0; i < nsrc; i++) {
        Src *s = &srcs[i]; if (!s->is_jar) continue;
        int isrt = 0; for (const char *q = s->path; *q; q++) if (!strncmp(q, "fpjvm_rt.jar", 12)) isrt = 1;
        for (int k = 0; k < s->nent; k++) {
            size_t nl = strlen(s->ent[k].name);
            if (nl > 6 && !strcmp(s->ent[k].name + nl - 6, ".class")) *(isrt ? rt : app) += s->ent[k].usize;
        }
    }
}

int res_size(const char *name, uint32_t *len) { Src *s; JEnt *j; return res_find(name, &s, &j, len); }

/* Read a resource straight into dst (size from res_size). Returns 1 on success. */
int res_read(const char *name, uint8_t *dst) {
    Src *s; JEnt *j; uint32_t size;
    if (!res_find(name, &s, &j, &size)) return 0;
    if (!j) {
        char path[512];
        while (*name == '/') name++;
        snprintf(path, sizeof path, "%s/%s", s->path, name);
        FILE *f = fopen(path, "rb");
        if (!f) return 0;
        int ok = fread(dst, 1, size, f) == size;
        fclose(f);
        return ok;
    }
    uint8_t hd[30];
    if (j->off > (uint32_t)INT32_MAX || fseek(s->f, (long)j->off, SEEK_SET) != 0) return 0;
    if (fread(hd, 1, 30, s->f) != 30 || rd32(hd) != 0x04034b50) return 0;
    uint64_t doff = (uint64_t)j->off + 30u + rd16(hd + 26) + rd16(hd + 28);
    if (doff > (uint64_t)INT32_MAX || fseek(s->f, (long)doff, SEEK_SET) != 0) return 0;
    if (j->method == 0) return fread(dst, 1, j->usize, s->f) == j->usize;
    if (j->method != 8) return 0;
    if (!plat_can_alloc(sizeof(Inf) + 64)) return 0;
    return inflate_file(s->f, j->csize, dst, j->usize) == 0;
}

uint8_t *res_load(const char *name, uint32_t *len) {
    uint32_t n;
    if (!res_size(name, &n)) return NULL;
    if (n > UINT32_MAX - 64u || !plat_can_alloc((size_t)n + 64u)) return NULL;
    uint8_t *buf = malloc(n ? n : 1);
    if (!buf) return NULL;
    if (!res_read(name, buf)) { free(buf); return NULL; }
    *len = n;
    return buf;
}
