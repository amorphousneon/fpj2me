/* mem.c - metadata arena, object heap and conservative mark-sweep GC */
#include "vm.h"
#include <stdarg.h>
#if defined(__x86_64__)
#include <sys/mman.h>
#endif

static uint8_t *meta_base, *meta_ptr, *meta_end, *heap_raw; static size_t meta_used, meta_total0, heap_raw_len;
static uint32_t heap_lo, heap_hi;
static uint32_t *bm_start, *bm_mark;
static uint32_t ngran;
static uint32_t fl_head;
#define NBIN 16                 /* holes of 8..128 bytes live in exact-size bins (O(1) small allocations, no walking past tiny holes) */
static uint32_t bins[NBIN + 1];
static uint32_t *mstack;
static uint32_t msp, mstack_cap = 8192;
static int mark_overflow;
int gc_count, gc_verbose;
static size_t free_bytes;

typedef struct { uint32_t size, next; } FB;

void die(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    fprintf(stderr, "fpjvm: fatal: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
    exit(2);
}

static void *big_alloc(size_t n) {
#if defined(__x86_64__)
    void *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0);
    if (p == MAP_FAILED) die("cannot map %zu bytes below 4GB", n);
    return p;
#else
    void *p = calloc(1, n);
    if (!p) die("out of memory (%zu bytes)", n);
    return p;
#endif
}

static int meta_grow(size_t n);
void *meta_alloc(size_t n) {
    n = (n + 7) & ~(size_t)7;
    if (meta_ptr + n > meta_end && !meta_grow(n)) die("out of metadata memory");
    void *p = meta_ptr;
    meta_ptr += n; meta_used += n;
    return p;
}

#define BIT_GET(bm, g) ((bm)[(g) >> 5] >> ((g) & 31) & 1)
#define BIT_SET(bm, g) ((bm)[(g) >> 5] |= 1u << ((g) & 31))
#define BIT_CLR(bm, g) ((bm)[(g) >> 5] &= ~(1u << ((g) & 31)))

void mem_init(size_t meta_bytes, size_t heap_bytes, size_t stack_words) {
    meta_base = meta_ptr = big_alloc(meta_bytes);
    meta_end = meta_base + meta_bytes; meta_total0 = meta_bytes;
    heap_bytes &= ~(size_t)7;
    uint8_t *h = big_alloc(heap_bytes + 8);
    heap_raw = h; heap_raw_len = heap_bytes + 8;
    heap_lo = (P2R(h) + 7) & ~7u;
    heap_hi = heap_lo + (uint32_t)heap_bytes;
    ngran = (uint32_t)(heap_bytes >> 3);
    bm_start = meta_alloc(((ngran + 31) / 32) * 4);
    bm_mark = meta_alloc(((ngran + 31) / 32) * 4);
    mstack = meta_alloc(mstack_cap * 4);
    FB *b = R2P(heap_lo);
    b->size = (uint32_t)heap_bytes; b->next = 0;
    fl_head = heap_lo;
    free_bytes = heap_bytes;
    vm.stack = meta_alloc(stack_words * 4);
    vm.stack_end = vm.stack + stack_words;
    vm.sp = vm.stack;
}

/* The metadata block is sized from the jar at start-up; if a game still needs more (many lazily loaded classes), take it from the
 * top of the heap, as long as the top of the heap is free (no GC here: a class may be half loaded). */
static uint32_t meta_stolen;
static int meta_grow(size_t n) {
    if (!heap_hi) return 0;
    uint32_t chunk = (uint32_t)((n + 65535) & ~(size_t)65535);
    {
        uint32_t last = 0; for (uint32_t l = fl_head; l; l = ((FB *)R2P(l))->next) last = l;
        if (last) {
            FB *b = R2P(last);
            if (last + b->size == heap_hi && b->size >= chunk + 8) {
                b->size -= chunk; heap_hi -= chunk; ngran = (heap_hi - heap_lo) >> 3; free_bytes -= chunk;
                meta_ptr = R2P(heap_hi); meta_end = meta_ptr + chunk; meta_stolen += chunk;
                memset(meta_ptr, 0, chunk);
                fprintf(stderr, "[metadata full: took %u KB from the top of the heap (total %u KB)]\n", chunk >> 10, meta_stolen >> 10);
                return 1;
            }
        }
    }
    return 0;
}

static int gc_oom_n;
extern unsigned pf_gc_ms, pf_gc_n;
extern uint32_t heap_evict_want;
void mem_reset(void) {
#if defined(__x86_64__)
    if (meta_base) munmap(meta_base, meta_total0);
    if (heap_raw) munmap(heap_raw, heap_raw_len);
#else
    free(meta_base);
    free(heap_raw);
#endif
    meta_base = meta_ptr = meta_end = heap_raw = NULL;
    meta_used = meta_total0 = heap_raw_len = meta_stolen = 0;
    heap_lo = heap_hi = ngran = fl_head = msp = 0;
    bm_start = bm_mark = mstack = NULL;
    memset(bins, 0, sizeof bins);
    free_bytes = 0; gc_count = 0; mark_overflow = 0; mstack_cap = 8192;
    heap_evict_hook = NULL;
    heap_evict_want = 0;
    gc_oom_n = 0;
    pf_gc_ms = 0;
    pf_gc_n = 0;
}

size_t mem_meta_used(void) { return meta_used; }
size_t mem_meta_total(void) { return meta_total0 + meta_stolen; }
size_t heap_free_bytes(void) { return free_bytes; }
size_t heap_total_bytes(void) { return heap_hi - heap_lo; }

/* Large objects are carved from the END of the highest free block that fits, small ones from the
 * start of the first fit: this keeps big arrays (images, resources) away from the small-object
 * churn at the bottom of the heap, which is what fragments a non-moving collector. */
#define LARGE_BYTES 32768   /* was 2048: 2-32 KB arrays (vertex buffers, small textures) interleaved with the 64-150 KB texture blocks at the top and left holes too small for a 256 KB request */
static uint32_t try_alloc_large(uint32_t bytes) {
    /* best fit (smallest block that is big enough; the highest one among equals): freed 128-150 KB textures leave holes of exactly
       that size, so reusing those first keeps the 250+ KB holes whole for the game's next 256-300 KB buffer */
    uint32_t *link = &fl_head, *best = NULL, bsz = 0xffffffffu;
    while (*link) { FB *b = R2P(*link); if (b->size >= bytes && b->size <= bsz) { best = link; bsz = b->size; } link = &b->next; }
    if (!best) return 0;
    FB *b = R2P(*best); uint32_t cur = *best, rest = b->size - bytes;
    if (rest >= 8) { b->size = rest; free_bytes -= bytes; return cur + rest; }
    bytes += rest; *best = b->next; free_bytes -= bytes;
    return cur;
}

static inline void bin_push(uint32_t a, uint32_t len) { FB *b = R2P(a); b->size = len; b->next = bins[len >> 3]; bins[len >> 3] = a; }

static uint32_t try_alloc(uint32_t bytes) {
    if (bytes >= LARGE_BYTES) return try_alloc_large(bytes);
    if (bytes <= NBIN * 8) {
        for (uint32_t k = bytes >> 3; k <= NBIN; k++) {
            uint32_t cur = bins[k];
            if (!cur) continue;
            FB *b = R2P(cur);
            bins[k] = b->next;
            uint32_t rest = (k << 3) - bytes;
            if (rest) bin_push(cur + bytes, rest);
            free_bytes -= bytes;
            return cur;
        }
    }
    uint32_t *link = &fl_head;
    while (*link) {
        FB *b = R2P(*link);
        if (b->size >= bytes) {
            uint32_t cur = *link, rest = b->size - bytes;
            if (rest >= 8) {
                if (rest <= NBIN * 8) { *link = b->next; bin_push(cur + bytes, rest); }
                else {
                    uint32_t nb = cur + bytes;
                    FB *n = R2P(nb);
                    n->size = rest; n->next = b->next;
                    *link = nb;
                }
            } else {
                bytes += rest;
                *link = b->next;
            }
            free_bytes -= bytes;
            return cur;
        }
        link = &b->next;
    }
    return 0;
}

static uint32_t obj_bytes(const Class *c, uint32_t len) {
    uint32_t n = c->is_array ? 8 + len * c->elemsize : (uint32_t)c->inst_words * 4;
    return (n + 7) & ~7u;
}

/* debug: live-object breakdown by class (after a GC) */
void heap_stats(void) {
    struct { const Class *c; uint32_t n, bytes; } t[64]; int nt = 0; uint32_t total = 0;
    for (uint32_t g = 0; g < ngran; g++) {
        if (!BIT_GET(bm_start, g)) continue;
        const uint32_t *o = OW(heap_lo + g * 8); const Class *c = (const Class *)R2P(o[0]);
        uint32_t b = obj_bytes(c, c->is_array ? o[1] : 0); total += b;
        int i; for (i = 0; i < nt && t[i].c != c; i++);
        if (i == nt) { if (nt == 64) continue; t[nt].c = c; t[nt].n = 0; t[nt].bytes = 0; nt++; }
        t[i].n++; t[i].bytes += b;
    }
    for (int k = 0; k < 14; k++) {
        int best = -1; for (int i = 0; i < nt; i++) if (t[i].c && (best < 0 || t[i].bytes > t[best].bytes)) best = i;
        if (best < 0) break;
        fprintf(stderr, "  %8u bytes  %6u objs  %s\n", t[best].bytes, t[best].n, t[best].c->name); t[best].c = NULL;
    }
    fprintf(stderr, "  live total %u of %u bytes (free %u)\n", total, (unsigned)(heap_hi - heap_lo), (unsigned)free_bytes);
    fprintf(stderr, "  metadata used %u of %u KB\n", (unsigned)(meta_used >> 10), (unsigned)((meta_total0 + meta_stolen) >> 10));
}

int (*heap_evict_hook)(uint32_t need);   /* optional: free memory by other means (swap file); returns 1 if it freed something */
void heap_each(void (*fn)(ref_t, void *), void *u) {
    for (uint32_t g = 0; g < ngran; g++) if (BIT_GET(bm_start, g)) fn(heap_lo + g * 8, u);
}

/* debug: where the free space and the big live objects sit (offsets in KB from the heap start) */
static void heap_layout(void) {
    uint32_t nb[5] = {0}, by[5] = {0};   /* free blocks by size: <4K, <16K, <64K, <256K, >=256K */
    uint32_t top[6][2] = {{0}}; int nt = 0;
    for (uint32_t l = fl_head; l; l = ((FB *)R2P(l))->next) {
        uint32_t sz = ((FB *)R2P(l))->size; int c = sz < 4096 ? 0 : sz < 16384 ? 1 : sz < 65536 ? 2 : sz < 262144 ? 3 : 4;
        nb[c]++; by[c] += sz;
        int i = nt < 6 ? nt++ : 5; if (i == 5 && nt == 6 && top[5][1] >= sz) continue;
        top[i][0] = l - heap_lo; top[i][1] = sz;
        for (int j = i; j > 0 && top[j][1] > top[j - 1][1]; j--) { uint32_t t0 = top[j][0], t1 = top[j][1]; top[j][0] = top[j - 1][0]; top[j][1] = top[j - 1][1]; top[j - 1][0] = t0; top[j - 1][1] = t1; }
    }
    fprintf(stderr, "  free blocks: <4K %u (%u KB), <16K %u (%u KB), <64K %u (%u KB), <256K %u (%u KB), >=256K %u (%u KB); in bins: other\n",
            nb[0], by[0] >> 10, nb[1], by[1] >> 10, nb[2], by[2] >> 10, nb[3], by[3] >> 10, nb[4], by[4] >> 10);
    for (int i = 0; i < nt; i++) fprintf(stderr, "  big free block at %u KB: %u KB\n", top[i][0] >> 10, top[i][1] >> 10);
    /* live objects >= 16 KB and a coarse occupancy strip (one char per 128 KB: live fraction 0-9) */
    for (uint32_t g = 0; g < ngran; g++) if (BIT_GET(bm_start, g)) {
        const uint32_t *o = OW(heap_lo + g * 8); const Class *c = (const Class *)R2P(o[0]);
        uint32_t b = obj_bytes(c, c->is_array ? o[1] : 0);
        if (b >= 16384) fprintf(stderr, "  live %u KB at %u KB: %s\n", b >> 10, (g * 8) >> 10, c->name);
    }
    uint32_t nstrip = (uint32_t)((heap_hi - heap_lo) >> 17) + 1; char strip[80]; if (nstrip > 79) nstrip = 79;
    for (uint32_t i = 0; i < nstrip; i++) strip[i] = '0';
    uint32_t live[80] = {0};
    for (uint32_t g = 0; g < ngran; g++) if (BIT_GET(bm_start, g)) {
        const uint32_t *o = OW(heap_lo + g * 8); const Class *c = (const Class *)R2P(o[0]);
        uint32_t k = (g * 8) >> 17; if (k < nstrip) live[k] += obj_bytes(c, c->is_array ? o[1] : 0);
    }
    for (uint32_t i = 0; i < nstrip; i++) { uint32_t d = live[i] * 10 / 131072; strip[i] = (char)('0' + (d > 9 ? 9 : d)); }
    strip[nstrip] = 0; fprintf(stderr, "  occupancy per 128 KB: %s\n", strip);
}

uint32_t heap_evict_want;   /* size of the failed allocation, for the swap hook */
/* walk the live objects in address order: fn(object, size, free bytes just before it); a final call with object 0 gives the free bytes at the end */
void heap_each_gap(void (*fn)(ref_t, uint32_t, uint32_t, void *), void *u) {
    uint32_t g = 0, prev_end = 0;
    while (g < ngran) {
        if ((g & 31) == 0 && bm_start[g >> 5] == 0) { g += 32; continue; }
        if (BIT_GET(bm_start, g)) {
            uint32_t a = heap_lo + g * 8; const uint32_t *o = OW(a); const Class *c = R2P(o[0]);
            uint32_t sz = obj_bytes(c, c->is_array ? o[1] : 0);
            fn(a, sz, (g - prev_end) * 8, u);
            g += sz >> 3; prev_end = g;
        } else g++;
    }
    fn(0, 0, (ngran > prev_end ? ngran - prev_end : 0) * 8, u);
}

ref_t heap_alloc(Class *cls, uint32_t arrlen) {
    uint64_t want = cls->is_array ? 8 + (uint64_t)arrlen * cls->elemsize : (uint64_t)cls->inst_words * 4;
    if (want > heap_hi - heap_lo) return 0;
    uint32_t bytes = obj_bytes(cls, arrlen);
    uint32_t a = try_alloc(bytes);
    if (!a) {
        heap_gc();
        a = try_alloc(bytes);
        heap_evict_want = bytes;
        for (int k = 1; !a && heap_evict_hook && k <= 4; k++) { if (!heap_evict_hook(bytes << k)) break; heap_gc(); a = try_alloc(bytes); }
        if (!a) {
            if (gc_verbose || gc_oom_n++ < 2) {   /* always report the first failures: which size, how much is free, who holds the heap */
                uint32_t big = 0; for (uint32_t l = fl_head; l; l = ((FB *)R2P(l))->next) if (((FB *)R2P(l))->size > big) big = ((FB *)R2P(l))->size;
                fprintf(stderr, "[OOM allocating %u bytes of %s: free %u, largest free block %u]\n", bytes, cls->name, (unsigned)free_bytes, big);
                heap_stats();
                heap_layout();
            }
            return 0;
        }
    }
    memset(R2P(a), 0, bytes);
    OW(a)[0] = P2R(cls);
    if (cls->is_array) OW(a)[1] = arrlen;
    BIT_SET(bm_start, (a - heap_lo) >> 3);
    return a;
}

void gc_mark_word(uint32_t w) {
    if (w < heap_lo || w >= heap_hi || (w & 7)) return;
    uint32_t g = (w - heap_lo) >> 3;
    if (!BIT_GET(bm_start, g) || BIT_GET(bm_mark, g)) return;
    BIT_SET(bm_mark, g);
    if (msp < mstack_cap) mstack[msp++] = w; else mark_overflow = 1;
}

void gc_mark_range(const uint32_t *b, const uint32_t *e) {
    for (; b < e; b++) gc_mark_word(*b);
}

static void scan_obj(uint32_t o) {
    uint32_t *w = OW(o);
    const Class *c = R2P(w[0]);
    if (c->is_array) {
        if (c->arrtype == 0) gc_mark_range(w + 2, w + 2 + w[1]);
    } else {
        gc_mark_range(w + 2, w + c->inst_words);
    }
}

static void drain(void) {
    while (msp) scan_obj(mstack[--msp]);
}

static void sweep(void) {
    uint32_t g = 0, run = 0; int in_run = 0;
    uint32_t *tail = &fl_head;
    fl_head = 0; free_bytes = 0; for (int i = 0; i <= NBIN; i++) bins[i] = 0;
#define FLUSH() do { if (in_run) { uint32_t a = heap_lo + run * 8, len = (g - run) * 8; \
        free_bytes += len; in_run = 0; if (len <= NBIN * 8) bin_push(a, len); else { FB *b = R2P(a); b->size = len; b->next = 0; *tail = a; tail = &b->next; } } } while (0)
    while (g < ngran) {
        if ((g & 31) == 0 && bm_start[g >> 5] == 0) {
            if (!in_run) { in_run = 1; run = g; }
            g += 32;
            if (g > ngran) g = ngran;
            continue;
        }
        if (BIT_GET(bm_start, g)) {
            uint32_t a = heap_lo + g * 8;
            const Class *c = R2P(OW(a)[0]);
            uint32_t gs = obj_bytes(c, c->is_array ? OW(a)[1] : 0) >> 3;
            if (BIT_GET(bm_mark, g)) {
                BIT_CLR(bm_mark, g);
                FLUSH();
            } else {
                BIT_CLR(bm_start, g);
                if (!in_run) { in_run = 1; run = g; }
            }
            g += gs;
        } else {
            if (!in_run) { in_run = 1; run = g; }
            g++;
        }
    }
    FLUSH();
#undef FLUSH
}

uint64_t plat_time_ms(void);
extern unsigned pf_gc_ms, pf_gc_n;
static void heap_gc_impl(void);
void heap_gc(void) { uint64_t t = plat_time_ms(); heap_gc_impl(); pf_gc_ms += (unsigned)(plat_time_ms() - t); pf_gc_n++; }
static void heap_gc_impl(void) {
    size_t before = free_bytes;
    gc_count++;
    memset(bm_mark, 0, ((ngran + 31) / 32) * 4);
    msp = 0; mark_overflow = 0;
    vm_enum_roots();
    drain();
    while (mark_overflow) {
        mark_overflow = 0;
        for (uint32_t g = 0; g < ngran; g++)
            if (BIT_GET(bm_start, g) && BIT_GET(bm_mark, g)) { scan_obj(heap_lo + g * 8); drain(); }
    }
    sweep();
    if (gc_verbose) fprintf(stderr, "[gc #%d: free %zu -> %zu of %zu bytes]\n", gc_count, before, free_bytes, heap_total_bytes());
}
