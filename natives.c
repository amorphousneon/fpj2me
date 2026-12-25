/* natives.c - native methods of the runtime library, string helpers, VM bootstrap */
#include "vm.h"
#include "fpmath.h"
#ifdef FPMATH_PC
#include <math.h>
#endif

extern ref_t oom_obj;
uint64_t plat_time_ms(void);
void plat_write(int fd, const char *buf, int n);
void plat_exit(int code);
void plat_yield_ms(uint32_t ms);

/* ---------------- strings ---------------- */
static inline uint32_t *S_VALUE_ARR(ref_t s) { return OW(OW(s)[vm.fld_str_value]); }

ref_t str_new_chars(const uint16_t *src, int n) {
    ref_t arr = heap_alloc(vm.prim_arr[T_CHAR], n);
    if (!arr) return 0;
    memcpy(OW(arr) + 2, src, (size_t)n * 2);
    root_push(&arr);
    ref_t s = heap_alloc(vm.cString, 0);
    root_pop(1);
    if (!s) return 0;
    OW(s)[vm.fld_str_value] = arr;
    OW(s)[vm.fld_str_count] = n;
    return s;
}

ref_t str_new_utf8(const char *u) {
    size_t len = strlen(u);
    if (!plat_can_alloc((len + 1) * 2)) { fprintf(stderr, "string constant too large: %u bytes, starts \"%.40s\"\n", (unsigned)len, u); return 0; }
    uint16_t *tmp = malloc((len + 1) * 2);
    if (!tmp) return 0;
    int n = 0;
    const uint8_t *p = (const uint8_t *)u;
    while (*p) {
        uint32_t c = *p++;
        if (c < 0x80) tmp[n++] = c;
        else if ((c & 0xe0) == 0xc0 && *p) { tmp[n++] = (c & 0x1f) << 6 | (*p++ & 0x3f); }
        else if ((c & 0xf0) == 0xe0 && p[0] && p[1]) { tmp[n++] = (c & 0x0f) << 12 | (p[0] & 0x3f) << 6 | (p[1] & 0x3f); p += 2; }
        else if ((c & 0xf8) == 0xf0 && p[0] && p[1] && p[2]) {
            uint32_t cp = (c & 7) << 18 | (p[0] & 0x3f) << 12 | (p[1] & 0x3f) << 6 | (p[2] & 0x3f); p += 3;
            cp -= 0x10000; tmp[n++] = 0xd800 | (cp >> 10); tmp[n++] = 0xdc00 | (cp & 0x3ff);
        } else tmp[n++] = '?';
    }
    ref_t s = str_new_chars(tmp, n);
    free(tmp);
    return s;
}

int str_to_utf8(ref_t s, char *out, int cap) {
    if (!s) { snprintf(out, cap, "null"); return 4; }
    int n = OW(s)[vm.fld_str_count];
    const uint16_t *c = (const uint16_t *)(S_VALUE_ARR(s) + 2);
    int o = 0;
    for (int i = 0; i < n; i++) {
        uint32_t ch = c[i];
        if (ch >= 0xd800 && ch < 0xdc00 && i + 1 < n && c[i + 1] >= 0xdc00 && c[i + 1] < 0xe000) {
            ch = 0x10000 + ((ch - 0xd800) << 10) + (c[i + 1] - 0xdc00); i++;
        }
        if (ch < 0x80) { if (o + 1 >= cap) break; out[o++] = ch; }
        else if (ch < 0x800) { if (o + 2 >= cap) break; out[o++] = 0xc0 | ch >> 6; out[o++] = 0x80 | (ch & 0x3f); }
        else if (ch < 0x10000) { if (o + 3 >= cap) break; out[o++] = 0xe0 | ch >> 12; out[o++] = 0x80 | (ch >> 6 & 0x3f); out[o++] = 0x80 | (ch & 0x3f); }
        else { if (o + 4 >= cap) break; out[o++] = 0xf0 | ch >> 18; out[o++] = 0x80 | (ch >> 12 & 0x3f); out[o++] = 0x80 | (ch >> 6 & 0x3f); out[o++] = 0x80 | (ch & 0x3f); }
    }
    out[o] = 0;
    return o;
}

static uint32_t str_hash(ref_t s) {
    uint32_t h = 0; int n = OW(s)[vm.fld_str_count];
    const uint16_t *c = (const uint16_t *)(S_VALUE_ARR(s) + 2);
    for (int i = 0; i < n; i++) h = h * 31 + c[i];
    return h;
}
static int str_eq(ref_t a, ref_t b) {
    int n = OW(a)[vm.fld_str_count];
    if (n != (int)OW(b)[vm.fld_str_count]) return 0;
    return !memcmp(S_VALUE_ARR(a) + 2, S_VALUE_ARR(b) + 2, (size_t)n * 2);
}

ref_t str_intern(ref_t s) {
    uint32_t h = str_hash(s) * 2654435761u;
    for (unsigned i = 0; i < INTERN_SIZE; i++) {
        unsigned k = (h + i) & (INTERN_SIZE - 1);
        if (!intern_tab[k]) { intern_tab[k] = s; return s; }
        if (str_eq(intern_tab[k], s)) return intern_tab[k];
    }
    die("string intern table full");
    return s;
}

ref_t class_mirror(Class *c) {
    if (c->mirror) return c->mirror;
    ref_t m = heap_alloc(vm.cClass, 0);
    if (!m) return 0;
    OW(m)[vm.fld_cls_handle] = P2R(c);
    c->mirror = m;
    return m;
}

/* ---------------- floating point to text (Java style) ---------------- */
static void fmt_fp(double v, int isf, char *out) {
    if (v != v) { strcpy(out, "NaN"); return; }
    if (isinf(v)) { strcpy(out, v < 0 ? "-Infinity" : "Infinity"); return; }
    if (v == 0) { strcpy(out, signbit(v) ? "-0.0" : "0.0"); return; }
    char digits[24]; int nd, neg = v < 0, e10;
    nd = fp_digits(v, isf, 0, digits, &e10);
    if (nd == 1) nd = fp_digits(v, isf, 2, digits, &e10); /* JDK picks the closest 2-digit decimal */
    while (nd > 1 && digits[nd - 1] == '0') nd--;
    digits[nd] = 0;
    char *o = out;
    if (neg) *o++ = '-';
    double av = fabs(v);
    if (av >= 1e-3 && av < 1e7) {
        if (e10 >= 0) {
            for (int i = 0; i <= e10; i++) *o++ = i < nd ? digits[i] : '0';
            *o++ = '.';
            if (nd <= e10 + 1) *o++ = '0';
            else for (int i = e10 + 1; i < nd; i++) *o++ = digits[i];
        } else {
            *o++ = '0'; *o++ = '.';
            for (int i = 0; i < -e10 - 1; i++) *o++ = '0';
            for (int i = 0; i < nd; i++) *o++ = digits[i];
        }
        *o = 0;
    } else {
        *o++ = digits[0]; *o++ = '.';
        if (nd > 1) for (int i = 1; i < nd; i++) *o++ = digits[i]; else *o++ = '0';
        sprintf(o, "E%d", e10);
    }
}

/* ---------------- native methods ---------------- */
static inline int64_t A64(const slot_t *p) { return (int64_t)(((uint64_t)(uint32_t)p[1] << 32) | (uint32_t)p[0]); }
static inline void R64(slot_t *p, int64_t v) { p[0] = (slot_t)(uint32_t)v; p[1] = (slot_t)(uint32_t)((uint64_t)v >> 32); }
static inline double AD(const slot_t *p) { union { int64_t i; double d; } u; u.i = A64(p); return u.d; }
static inline void RD(slot_t *p, double d) { union { int64_t i; double d; } u; u.d = d; R64(p, u.i); }
#define CLSOF(o) ((Class *)R2P(OW(o)[0]))

static void n_obj_hashCode(slot_t *a) { a[0] = (slot_t)((P2R(R2P(a[0])) >> 3) * 2654435761u >> 1); }
static void n_obj_getClass(slot_t *a) { ref_t m = class_mirror(CLSOF((ref_t)a[0])); if (!m) { vm_throw("java/lang/OutOfMemoryError", NULL); return; } a[0] = (slot_t)m; }
static void n_obj_clone(slot_t *a) {
    ref_t o = (ref_t)a[0]; Class *c = CLSOF(o); ref_t n;
    if (c->is_array) {
        n = heap_alloc(c, OW(o)[1]);
        if (!n) { vm_throw("java/lang/OutOfMemoryError", NULL); return; }
        memcpy(OW(n) + 2, OW(o) + 2, (size_t)OW(o)[1] * c->elemsize);
    } else {
        if (!class_assignable(c, vm.cCloneable)) { vm_throw("java/lang/CloneNotSupportedException", c->name); return; }
        n = heap_alloc(c, 0);
        if (!n) { vm_throw("java/lang/OutOfMemoryError", NULL); return; }
        memcpy(OW(n) + 2, OW(o) + 2, ((size_t)c->inst_words - 2) * 4);
    }
    a[0] = (slot_t)n;
}
static Class *cls_of(ref_t r) { return R2P(OW(r)[vm.fld_cls_handle]); }
static void n_cls_isAssignableFrom(slot_t *a) {
    if (!a[1]) { vm_throw("java/lang/NullPointerException", NULL); return; }
    a[0] = class_assignable(cls_of((ref_t)a[1]), cls_of((ref_t)a[0])) ? 1 : 0;
}
static void n_cls_isInstance(slot_t *a) { a[0] = a[1] ? (class_assignable(CLSOF((ref_t)a[1]), cls_of((ref_t)a[0])) ? 1 : 0) : 0; }
static void n_cls_isInterface(slot_t *a) { a[0] = cls_of((ref_t)a[0])->is_iface ? 1 : 0; }
static void n_cls_isArray(slot_t *a) { a[0] = cls_of((ref_t)a[0])->is_array ? 1 : 0; }
static void n_cls_getName(slot_t *a) {
    Class *c = R2P(OW((ref_t)a[0])[vm.fld_cls_handle]);
    char buf[300]; size_t i;
    for (i = 0; c->name[i] && i < sizeof buf - 1; i++) buf[i] = c->name[i] == '/' ? '.' : c->name[i];
    buf[i] = 0;
    ref_t s = str_new_utf8(buf);
    if (!s) { vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    a[0] = (slot_t)s;
}
static void n_cls_forName(slot_t *a) {
    char buf[300]; ref_t s = (ref_t)a[0];
    if (!s) { vm_throw("java/lang/NullPointerException", NULL); return; }
    str_to_utf8(s, buf, sizeof buf);
    for (char *p = buf; *p; p++) if (*p == '.') *p = '/';
    Class *c = class_load(buf);
    if (!c) { if (!vm.exc) vm_throw("java/lang/ClassNotFoundException", buf); return; }
    if (class_init(c)) return;
    ref_t m = class_mirror(c);
    if (!m) { vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    a[0] = (slot_t)m;
}
static void n_cls_alloc0(slot_t *a) {
    Class *c = R2P(OW((ref_t)a[0])[vm.fld_cls_handle]);
    if (class_init(c)) return;
    if (c->access & (ACC_ABSTRACT | ACC_INTERFACE)) { vm_throw("java/lang/InstantiationException", c->name); return; }
    ref_t o = heap_alloc(c, 0);
    if (!o) { vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    a[0] = (slot_t)o;
}
/* Class.ctor0(Object): the interpreter turns this call into a normal invocation of <init>()V (see do_invoke), so the constructor runs in the scheduler and may block. */
void n_cls_ctor0(slot_t *a) { (void)a; vm_throw("java/lang/InternalError", "ctor0"); }
static void n_cls_newInstance(slot_t *a) {
    Class *c = R2P(OW((ref_t)a[0])[vm.fld_cls_handle]);
    if (class_init(c)) return;
    Method *ctor = NULL;
    for (int ci = 0; ci < c->nmethods; ci++) {
        Method *cm = &c->methods[ci];
        if (!(cm->access & ACC_STATIC) && !strcmp(cm->name, "<init>") && !strcmp(cm->desc, "()V")) { ctor = cm; break; }
    }
    if (!ctor || (c->access & (ACC_ABSTRACT | ACC_INTERFACE))) { vm_throw("java/lang/InstantiationException", c->name); return; }
    ref_t o = heap_alloc(c, 0);
    if (!o) { vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    slot_t arg = (slot_t)o;
    root_push(&o);
    int rc = vm_call(ctor, &arg, 1, NULL);
    root_pop(1);
    if (rc) return;
    a[0] = (slot_t)o;
}
static void n_str_intern(slot_t *a) { a[0] = (slot_t)str_intern((ref_t)a[0]); }

/* java.util.Vector hot accessors as natives: no monitor enter/exit and no frame for a field read */
static int vec_ed = -1, vec_ec;
static int vec_init(void) {
    Class *c = class_find("java/util/Vector"); Field *f;
    if (!c) return 0;
    f = class_find_field(c, "elementData", "[Ljava/lang/Object;"); if (!f) return 0; vec_ed = f->slot;
    f = class_find_field(c, "elementCount", "I"); if (!f) return 0; vec_ec = f->slot;
    return 1;
}
static void n_vec_size(slot_t *a) {
    if (vec_ed < 0 && !vec_init()) { vm_throw("java/lang/InternalError", "Vector"); return; }
    a[0] = OW((ref_t)a[0])[vec_ec];
}
static void n_vec_elementAt(slot_t *a) {
    if (vec_ed < 0 && !vec_init()) { vm_throw("java/lang/InternalError", "Vector"); return; }
    const uint32_t *v = OW((ref_t)a[0]); int32_t i = (int32_t)a[1], n = (int32_t)v[vec_ec];
    if (i >= n || i < 0) { char b[40]; snprintf(b, sizeof b, "%d >= %d", i, n); vm_throw("java/lang/ArrayIndexOutOfBoundsException", b); return; }
    a[0] = OW((ref_t)v[vec_ed])[2 + i];
}
static void n_sys_arraycopy(slot_t *a) {
    ref_t src = (ref_t)a[0], dst = (ref_t)a[2]; int32_t sp = a[1], dp = a[3], n = a[4];
    if (!src || !dst) { vm_throw("java/lang/NullPointerException", NULL); return; }
    Class *sc = CLSOF(src), *dc = CLSOF(dst);
    if (!sc->is_array || !dc->is_array || sc->arrtype != dc->arrtype) { vm_throw("java/lang/ArrayStoreException", "arraycopy: type mismatch"); return; }
    if (sp < 0 || dp < 0 || n < 0 || (int64_t)sp + n > (int64_t)OW(src)[1] || (int64_t)dp + n > (int64_t)OW(dst)[1]) {
        vm_throw("java/lang/ArrayIndexOutOfBoundsException", "arraycopy: length out of bounds"); return;
    }
    if (sc->arrtype == 0 && !class_assignable(sc->elem, dc->elem)) {
        for (int i = 0; i < n; i++) {
            ref_t e = OW(src)[2 + sp + i];
            if (e && !class_assignable(CLSOF(e), dc->elem)) { vm_throw("java/lang/ArrayStoreException", NULL); return; }
            OW(dst)[2 + dp + i] = e;
        }
        return;
    }
    memmove((uint8_t *)(OW(dst) + 2) + (size_t)dp * dc->elemsize, (uint8_t *)(OW(src) + 2) + (size_t)sp * sc->elemsize, (size_t)n * sc->elemsize);
}
static void n_cls_res0(slot_t *a) {
    char name[300]; uint32_t len;
    if (!a[0]) { vm_throw("java/lang/NullPointerException", NULL); return; }
    str_to_utf8(a[0], name, sizeof name);
    if (!res_size(name, &len)) { a[0] = 0; return; }
    ref_t arr = heap_alloc(vm.prim_arr[T_BYTE], len);
    if (!arr) { vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    if (!res_read(name, (uint8_t *)(OW(arr) + 2))) { vm_throw("java/io/IOException", "resource read failed"); return; }
    a[0] = arr;
}
static void n_sys_millis(slot_t *a) { R64(a, (int64_t)plat_time_ms()); }
static void n_sys_exit(slot_t *a) { plat_exit(a[0]); }
static void n_sys_idhash(slot_t *a) { a[0] = a[0] ? (slot_t)((P2R(R2P(a[0])) >> 3) * 2654435761u >> 1) : 0; }
static void n_sys_gc(slot_t *a) { (void)a; heap_gc(); }
static void n_rt_free(slot_t *a) { R64(a, (int64_t)heap_free_bytes()); }
static void n_rt_total(slot_t *a) { R64(a, (int64_t)heap_total_bytes()); }

#define MATH1(NAME, EXPR) static void NAME(slot_t *a) { double x = AD(a); RD(a, EXPR); }
MATH1(n_sqrt, sqrt(x)) MATH1(n_sin, sin(x)) MATH1(n_cos, cos(x)) MATH1(n_tan, tan(x))
MATH1(n_asin, asin(x)) MATH1(n_acos, acos(x)) MATH1(n_atan, atan(x)) MATH1(n_exp, exp(x))
MATH1(n_log, log(x)) MATH1(n_floor, floor(x)) MATH1(n_ceil, ceil(x))
static void n_atan2(slot_t *a) { RD(a, atan2(AD(a), AD(a + 2))); }
static void n_pow(slot_t *a) { RD(a, pow(AD(a), AD(a + 2))); }

static void n_f2bits(slot_t *a) { union { float f; int32_t i; } u; u.i = a[0]; if (u.f != u.f) u.i = 0x7fc00000; a[0] = u.i; }
static void n_d2bits(slot_t *a) { double d = AD(a); if (d != d) R64(a, 0x7ff8000000000000LL); }
static void n_nopsame(slot_t *a) { (void)a; }
static void n_f2str(slot_t *a) { union { float f; int32_t i; } u; u.i = a[0]; char b[64]; fmt_fp((double)u.f, 1, b);
    ref_t s = str_new_utf8(b); if (!s) { vm_throw("java/lang/OutOfMemoryError", NULL); return; } a[0] = (slot_t)s; }
static void n_d2str(slot_t *a) { char b[64]; fmt_fp(AD(a), 0, b);
    ref_t s = str_new_utf8(b); if (!s) { vm_throw("java/lang/OutOfMemoryError", NULL); return; } a[0] = (slot_t)s; }
static void n_parseDouble(slot_t *a) {
    ref_t s = (ref_t)a[0]; char b[128];
    if (!s) { vm_throw("java/lang/NullPointerException", NULL); return; }
    str_to_utf8(s, b, sizeof b);
    char *st = b; while (*st == ' ') st++;
    char *e; double d = strtod(st, &e);
    while (*e == ' ') e++;
    if (e == st || *e) { vm_throw("java/lang/NumberFormatException", b); return; }
    RD(a, d);
}

extern Method *jtr_m[8]; extern unsigned jtr_off[8]; extern int jtr_n; extern ref_t jtr_exc;
static void n_thr_where(slot_t *a) {
    char b[700]; int o = 0;
    a[0] = (ref_t)a[0] == jtr_exc && jtr_n ? 1 : 0;
    if (!a[0]) return;
    for (int i = 0; i < jtr_n && o < 600; i++) if (jtr_m[i] && (uintptr_t)jtr_m[i] > 1)
        o += snprintf(b + o, sizeof b - o, "\tat %s.%s (pc %u)\n", jtr_m[i]->cls->name, jtr_m[i]->name, jtr_off[i]);
    ref_t s = str_new_utf8(b); a[0] = (slot_t)s;
}
static void n_ps_write(slot_t *a) {
    int fd = a[0]; ref_t s = (ref_t)a[1];
    if (!s) { plat_write(fd, "null", 4); return; }
    int n = OW(s)[vm.fld_str_count];
    if (n < 0 || (uint64_t)n * 4u + 1u > UINT32_MAX || !plat_can_alloc((size_t)n * 4u + 64u)) {
        vm_throw("java/lang/OutOfMemoryError", NULL); return;
    }
    char *buf = malloc((size_t)n * 4u + 1u);
    if (!buf) { vm_throw("java/lang/OutOfMemoryError", NULL); return; }
    int len = str_to_utf8(s, buf, n * 4 + 1);
    plat_write(fd, buf, len);
    free(buf);
}

/* Configurable system properties (populated by main.c / fpjvm.cfg) */
const char *vm_platform = "Nokia6300";
extern int gfx_midlet_w, gfx_midlet_h;
static void n_sys_prop0(slot_t *a) {
    char key[96], val[64];
    ref_t ks = (ref_t)a[0];
    a[0] = 0;
    if (!ks) return;
    str_to_utf8(ks, key, sizeof key);
    if (!strcmp(key, "microedition.platform") && vm_platform && vm_platform[0]) {
        ref_t s = str_new_utf8(vm_platform);
        a[0] = (slot_t)s;
    } else if (!strcmp(key, "screen.width")) {
        snprintf(val, sizeof val, "%d", gfx_midlet_w);
        a[0] = (slot_t)str_new_utf8(val);
    } else if (!strcmp(key, "screen.height")) {
        snprintf(val, sizeof val, "%d", gfx_midlet_h);
        a[0] = (slot_t)str_new_utf8(val);
    }
}

/* ---- comm:usb GCF transport (Round 10/11/12 UsbCast pipe) ------------ */
#ifdef FP_PHONE
#include "platform.h"
#else
int __attribute__((weak)) fp_usb_init(void) { return -1; }
int __attribute__((weak)) fp_usb_read(void *dst, unsigned len) { (void)dst; (void)len; return -1; }
int __attribute__((weak)) fp_usb_write(const void *src, unsigned len) { (void)src; (void)len; return -1; }
unsigned __attribute__((weak)) fp_usb_available(void) { return 0; }
#endif

static volatile int usb_aborted;
#define FPJ_USB_KEY_POLL_MS 16u

void usb_reset_abort(void) { usb_aborted = 0; }

/* Three-phase bulk RX fill loop (Round 12):
 *  - IDLE (got == 0): yield with plat_yield_ms(2) so EP0 enumeration stays alive
 *  - ACTIVE (got > 0, got < len): tight spin over fp_usb_read() with NO sleeps
 *    (avoids SC6531E 10-16 ms timer-tick stall per 64-byte bulk packet)
 *  - Checks usb_aborted every pass and breaks/yields at ~16 ms cadence so other
 *    threads (e.g. RSOFT key handler calling close() -> usbAbort()) interrupt cleanly. */
static int usb_fill(uint8_t *dst, int len) {
    int got = 0;
    uint64_t last_poll = plat_time_ms();
    while (got < len) {
        if (usb_aborted) return got ? got : -1;
        int n = fp_usb_read(dst + got, (unsigned)(len - got));
        if (n < 0) return got ? got : -1;
        if (n > 0) {
            got += n;
            if (got >= len) break;
            continue;
        }
        if (got == 0) {
            plat_yield_ms(2);
            if (nthreads_alive > 1) return 0; /* caller retries via vm.retry */
            last_poll = plat_time_ms();
        } else {
            uint64_t now = plat_time_ms();
            if (now - last_poll >= FPJ_USB_KEY_POLL_MS) {
                extern void diag_pump_keys(void);
                diag_pump_keys();
                last_poll = now;
                if (nthreads_alive > 1) return got; /* yield to UI/key thread */
            }
        }
    }
    return got;
}

static void n_usb_init(slot_t *a) {
    usb_aborted = 0;
    a[0] = fp_usb_init();
}
static void n_usb_read(slot_t *a) {
    ref_t br = (ref_t)a[0];
    int off = a[1], len = a[2];
    if (!br) { vm_throw("java/lang/NullPointerException", NULL); return; }
    int alen = (int)OW(br)[1];
    if (off < 0 || len < 0 || len > alen - off) { vm_throw("java/lang/ArrayIndexOutOfBoundsException", NULL); return; }
    if (len == 0) { a[0] = 0; return; }
    if (usb_aborted) { a[0] = -1; return; }
    uint8_t *dst = (uint8_t *)(OW(br) + 2) + off;
    int r = usb_fill(dst, len);
    if (r == 0 && !usb_aborted && nthreads_alive > 1) {
        vm.retry = 1;
        vm.sw = 1;
        return;
    }
    a[0] = r;
}
static void n_usb_write(slot_t *a) {
    ref_t br = (ref_t)a[0];
    int off = a[1], len = a[2];
    if (!br) { vm_throw("java/lang/NullPointerException", NULL); return; }
    int alen = (int)OW(br)[1];
    if (off < 0 || len < 0 || len > alen - off) { vm_throw("java/lang/ArrayIndexOutOfBoundsException", NULL); return; }
    if (len == 0) { a[0] = 0; return; }
    const uint8_t *src = (const uint8_t *)(OW(br) + 2) + off;
    a[0] = fp_usb_write(src, (unsigned)len);
}
static void n_usb_available(slot_t *a) { a[0] = (slot_t)fp_usb_available(); }
static void n_usb_abort(slot_t *a) { (void)a; usb_aborted = 1; }

static const struct { const char *key; native_fn fn; } native_tab[] = {
    { "java/lang/Object.hashCode()I", n_obj_hashCode },
    { "java/util/Vector.size()I", n_vec_size },
    { "java/util/Vector.elementAt(I)Ljava/lang/Object;", n_vec_elementAt },
    { "java/lang/Object.getClass()Ljava/lang/Class;", n_obj_getClass },
    { "java/lang/Object.clone()Ljava/lang/Object;", n_obj_clone },
    { "java/lang/Class.res0(Ljava/lang/String;)[B", n_cls_res0 },
    { "java/lang/Class.getName()Ljava/lang/String;", n_cls_getName },
    { "java/lang/Class.isAssignableFrom(Ljava/lang/Class;)Z", n_cls_isAssignableFrom },
    { "java/lang/Class.isInstance(Ljava/lang/Object;)Z", n_cls_isInstance },
    { "java/lang/Class.isInterface()Z", n_cls_isInterface },
    { "java/lang/Class.isArray()Z", n_cls_isArray },
    { "java/lang/Class.forName(Ljava/lang/String;)Ljava/lang/Class;", n_cls_forName },
    { "java/lang/Class.newInstance()Ljava/lang/Object;", n_cls_newInstance },
    { "java/lang/Class.alloc0()Ljava/lang/Object;", n_cls_alloc0 },
    { "java/lang/Class.ctor0(Ljava/lang/Object;)V", n_cls_ctor0 },
    { "java/lang/String.intern()Ljava/lang/String;", n_str_intern },
    { "java/lang/System.arraycopy(Ljava/lang/Object;ILjava/lang/Object;II)V", n_sys_arraycopy },
    { "java/lang/System.currentTimeMillis()J", n_sys_millis },
    { "java/lang/System.exit(I)V", n_sys_exit },
    { "java/lang/System.identityHashCode(Ljava/lang/Object;)I", n_sys_idhash },
    { "java/lang/System.gc()V", n_sys_gc },
    { "java/lang/System.prop0(Ljava/lang/String;)Ljava/lang/String;", n_sys_prop0 },
    { "javax/microedition/io/UsbConnection.usbInit()I", n_usb_init },
    { "javax/microedition/io/UsbConnection.usbRead([BII)I", n_usb_read },
    { "javax/microedition/io/UsbConnection.usbWrite([BII)I", n_usb_write },
    { "javax/microedition/io/UsbConnection.usbAvailable()I", n_usb_available },
    { "javax/microedition/io/UsbConnection.usbAbort()V", n_usb_abort },
    { "java/lang/Runtime.freeMemory()J", n_rt_free }, { "java/lang/Runtime.totalMemory()J", n_rt_total },
    { "java/lang/Runtime.gc()V", n_sys_gc },
    { "java/lang/Math.sqrt(D)D", n_sqrt }, { "java/lang/Math.sin(D)D", n_sin }, { "java/lang/Math.cos(D)D", n_cos },
    { "java/lang/Math.tan(D)D", n_tan }, { "java/lang/Math.asin(D)D", n_asin }, { "java/lang/Math.acos(D)D", n_acos },
    { "java/lang/Math.atan(D)D", n_atan }, { "java/lang/Math.exp(D)D", n_exp }, { "java/lang/Math.log(D)D", n_log },
    { "java/lang/Math.floor(D)D", n_floor }, { "java/lang/Math.ceil(D)D", n_ceil },
    { "java/lang/Math.atan2(DD)D", n_atan2 }, { "java/lang/Math.pow(DD)D", n_pow },
    { "java/lang/Float.floatToIntBits(F)I", n_f2bits }, { "java/lang/Float.intBitsToFloat(I)F", n_nopsame },
    { "java/lang/Float.toString(F)Ljava/lang/String;", n_f2str },
    { "java/lang/Double.doubleToLongBits(D)J", n_d2bits }, { "java/lang/Double.longBitsToDouble(J)D", n_nopsame },
    { "java/lang/Double.toString(D)Ljava/lang/String;", n_d2str },
    { "java/lang/Double.parseDouble(Ljava/lang/String;)D", n_parseDouble },
    { "java/io/PrintStream.write0(ILjava/lang/String;)V", n_ps_write },
    { "java/lang/Throwable.where0(Ljava/lang/Throwable;)Ljava/lang/String;", n_thr_where },
    { NULL, NULL }
};

extern struct { const char *key; native_fn fn; } thread_natives[], gfx_natives[], m3g_natives[];

/* ---------------- guarded intrinsics ----------------
   Pure-arithmetic methods of known games are replaced by native C that performs exactly the same integer/float operations
   (same results, bit for bit).  A method is only replaced when class name, method name, descriptor, bytecode length AND an
   FNV-1a hash of its bytecode all match, so a different game or version never gets one by accident. */
static int ifld(const char *cls, const char *fld) {
    Class *c = class_find(cls); if (!c) return -1;
    for (int i = 0; i < c->nfields; i++) if (!(c->fields[i].access & ACC_STATIC) && !strcmp(c->fields[i].name, fld) && !strcmp(c->fields[i].desc, "I")) return c->fields[i].slot;
    return -1;
}
/* Deep 3D (Nokia): dt.a(J)I  fixed-point (20.12) square root, 31 Newton-like steps */
static void i_dt_sqrt(slot_t *a) {
    int64_t L = A64(a); uint64_t g; int32_t s;
    if (L == 0) { a[0] = 0; return; }
    s = 0x7fffffff; g = (uint64_t)(int64_t)s;
    for (int i = 30; i >= 0; i--) {
        s >>= 1;
        int64_t d = L - ((int64_t)(g * g) >> 12);
        if (d > 0) g += (uint64_t)(int64_t)s;
        else if (d < 0) g -= (uint64_t)(int64_t)s;
        else { a[0] = (slot_t)(uint32_t)g; return; }
    }
    a[0] = (slot_t)(uint32_t)g;
}
/* Deep 3D: dt.d(I)I  fast inverse square root, one Newton step, abs() of the result */
static void i_dt_rsqrt(slot_t *a) {
    int32_t x = (int32_t)a[0], half = x >> 1;
    float f = (float)x * 0x1p-12f;
    union { float f; int32_t i; } u; u.f = f;
    int32_t bits = 1597463174 - (u.i >> 1);
    u.i = bits; float g = u.f * 4096.0f;
    int32_t y = g != g ? 0 : g >= 2147483648.0f ? INT32_MAX : g <= -2147483648.0f ? INT32_MIN : (int32_t)g;
    int32_t t = (int32_t)((uint32_t)half * (uint32_t)y) >> 12;
    t = (int32_t)((uint32_t)t * (uint32_t)y) >> 12;
    int32_t r = (int32_t)((uint32_t)y * (uint32_t)(6144 - t)) >> 12;
    a[0] = (slot_t)(uint32_t)(r < 0 ? (int32_t)(0u - (uint32_t)r) : r);
}
/* Deep 3D: bn.a(Lx;Lx;)Lx;  3x4 fixed-point transform of a vector */
static int bn_s[15], x_s[3], bn_init_done;
static void i_bn_xform(slot_t *a) {
    if (!bn_init_done) {
        static const char *bf[15] = { "g","j","h","m","i","a","d","k","n","b","e","l","o","c","f" };
        for (int i = 0; i < 15; i++) {
            bn_s[i] = ifld("bn", bf[i]);
            if (bn_s[i] < 0) { bn_init_done = -1; break; }
        }
        if (bn_init_done >= 0) {
            x_s[0] = ifld("x", "a"); x_s[1] = ifld("x", "b"); x_s[2] = ifld("x", "c");
            if (x_s[0] < 0 || x_s[1] < 0 || x_s[2] < 0) bn_init_done = -1;
            else bn_init_done = 1;
        }
    }
    if (bn_init_done < 0) { vm_throw("java/lang/NoSuchFieldError", "bn/x"); return; }
    ref_t t = (ref_t)a[0], v = (ref_t)a[1], o = (ref_t)a[2];
    if (!t || !v || !o) { vm_throw("java/lang/NullPointerException", NULL); return; }
    const uint32_t *T = OW(t), *V = OW(v); uint32_t *O = OW(o);
#define F(i) ((int32_t)T[bn_s[i]])
#define M12(p, q) ((int32_t)((uint32_t)(p) * (uint32_t)(q)) >> 12)
    int32_t va = (int32_t)V[x_s[0]], vb = (int32_t)V[x_s[1]], vc = (int32_t)V[x_s[2]];
    int64_t r0 = (((int64_t)M12(F(0), F(1)) * va) >> 12) + (((int64_t)M12(F(2), F(3)) * vb) >> 12) + (((int64_t)M12(F(4), F(5)) * vc) >> 12) + F(6);
    int64_t r1 = (((int64_t)M12(F(0), F(7)) * va) >> 12) + (((int64_t)M12(F(2), F(8)) * vb) >> 12) + (((int64_t)M12(F(4), F(9)) * vc) >> 12) + F(10);
    int64_t r2 = (((int64_t)M12(F(0), F(11)) * va) >> 12) + (((int64_t)M12(F(2), F(12)) * vb) >> 12) + (((int64_t)M12(F(4), F(13)) * vc) >> 12) + F(14);
#undef F
#undef M12
    O[x_s[0]] = (uint32_t)r0; O[x_s[1]] = (uint32_t)r1; O[x_s[2]] = (uint32_t)r2;
    a[0] = a[2];
}
/* Line-segment intersection test used by track/wall collision loops: float parameter t of the first segment, or -1.
   Same float operations in the same order as the bytecode, so results are bit-identical.  The two divisions are skipped
   when the quotient is certainly outside 0..1 (|numerator| >= 2*|denominator|, compared on the float bit patterns). */
typedef union { float f; uint32_t u; } fbits;
static void i_seg_isect(slot_t *a) {
    fbits p[8], d, tn, un, r; int i;
    for (i = 0; i < 8; i++) p[i].u = a[i];
    float f0 = p[0].f, f1 = p[1].f, f2 = p[2].f, f3 = p[3].f, f4 = p[4].f, f5 = p[5].f, f6 = p[6].f, f7 = p[7].f;
    float m1 = f7 - f5, m2 = f2 - f0, m3 = f6 - f4, m4 = f3 - f1;
    float p1 = m1 * m2, p2 = m3 * m4;
    d.f = p1 - p2;
    if (d.f == 0.0f) { r.f = -1.0f; a[0] = r.u; return; }
    float n1 = f1 - f5, n2 = f0 - f4;
    float q1 = m3 * n1, q2 = m1 * n2;
    tn.f = q1 - q2;
    uint32_t da = d.u & 0x7fffffffu, ta = tn.u & 0x7fffffffu;
    int dnorm = da >= 0x00800000u && da < 0x7f000000u;
    if (dnorm && ta <= 0x7f800000u && ta >= da + 0x00800000u) { r.f = -1.0f; a[0] = r.u; return; }
    float q3 = m2 * n1, q4 = m4 * n2;
    un.f = q3 - q4;
    ta = un.u & 0x7fffffffu;
    if (dnorm && ta <= 0x7f800000u && ta >= da + 0x00800000u) { r.f = -1.0f; a[0] = r.u; return; }
    float t = tn.f / d.f, u = un.f / d.f;
    if (t >= 0.0f && t <= 1.0f && u >= 0.0f && u <= 1.0f) r.f = t; else r.f = -1.0f;
    a[0] = r.u;
}
static const struct { const char *cls, *name, *desc; uint32_t len, hash; native_fn fn; } intr_tab[] = {
    { "dt", "a", "(J)I",       89, 3874921321u, i_dt_sqrt },
    { "dt", "d", "(I)I",       55, 1280838234u, i_dt_rsqrt },
    { "bn", "a", "(Lx;Lx;)Lx;", 249, 1022653626u, i_bn_xform },
    { "baltorogames/a/c", "a", "(FFFFFFFF)F", 109, 2681964199u, i_seg_isect },
    { NULL, NULL, NULL, 0, 0, NULL }
};
native_fn intrinsic_lookup(const char *cls, const char *name, const char *desc, const uint8_t *code, uint32_t len) {
    for (int i = 0; intr_tab[i].cls; i++) {
        if (len != intr_tab[i].len || strcmp(cls, intr_tab[i].cls) || strcmp(name, intr_tab[i].name) || strcmp(desc, intr_tab[i].desc)) continue;
        uint32_t h = 2166136261u; for (uint32_t k = 0; k < len; k++) h = (h ^ code[k]) * 16777619u;
        if (h == intr_tab[i].hash) return intr_tab[i].fn;
    }
    return NULL;
}

native_fn native_lookup(const char *cls, const char *name, const char *desc) {
    char key[400];
    snprintf(key, sizeof key, "%s.%s%s", cls, name, desc);
    for (int i = 0; native_tab[i].key; i++) if (!strcmp(native_tab[i].key, key)) return native_tab[i].fn;
    for (int i = 0; thread_natives[i].key; i++) if (!strcmp(thread_natives[i].key, key)) return thread_natives[i].fn;
    for (int i = 0; gfx_natives[i].key; i++) if (!strcmp(gfx_natives[i].key, key)) return gfx_natives[i].fn;
    for (int i = 0; m3g_natives[i].key; i++) if (!strcmp(m3g_natives[i].key, key)) return m3g_natives[i].fn;
    return NULL;
}

/* ---------------- bootstrap ---------------- */
static int field_slot(Class *c, const char *name) {
    for (int i = 0; i < c->nfields; i++) if (!(c->fields[i].access & ACC_STATIC) && !strcmp(c->fields[i].name, name)) return c->fields[i].slot;
    die("runtime class %s lacks field %s", c->name, name);
    return 0;
}

void natives_reset(void) { vec_ed = -1; bn_init_done = 0; usb_aborted = 0; }

void natives_init(void) {
    thread_boot();
    static const char *prim[] = { "[Z", "[C", "[F", "[D", "[B", "[S", "[I", "[J" };
    vm.cObject = class_load("java/lang/Object");
    if (!vm.cObject) die("cannot find java/lang/Object on classpath '%s'", vm.classpath);
    vm.cCloneable = class_load("java/lang/Cloneable");
    for (int i = 0; i < 8; i++) vm.prim_arr[T_BOOLEAN + i] = class_array_by_name(prim[i]);
    vm.cString = class_load("java/lang/String");
    vm.cClass = class_load("java/lang/Class");
    vm.cThrowable = class_load("java/lang/Throwable");
    if (!vm.cString || !vm.cClass || !vm.cThrowable) die("runtime library incomplete");
    vm.fld_str_value = field_slot(vm.cString, "value");
    vm.fld_str_count = field_slot(vm.cString, "count");
    vm.fld_thr_msg = field_slot(vm.cThrowable, "detailMessage");
    vm.fld_cls_handle = field_slot(vm.cClass, "handle");
    class_init(vm.cString);
    Class *oc = class_load("java/lang/OutOfMemoryError");
    if (!oc) die("runtime library lacks OutOfMemoryError");
    class_init(oc);
    oom_obj = heap_alloc(oc, 0);
}
