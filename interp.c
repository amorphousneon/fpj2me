/* interp.c - bytecode interpreter (software handlers for every opcode) */
#include "vm.h"
#include "fpmath.h"
#ifdef FPMATH_PC
#include <math.h>
#endif

struct VM vm;
ref_t intern_tab[INTERN_SIZE];
static ref_t *roots[64];
static int nroots;
ref_t oom_obj;
const char *cp_class_name(const Class *c, uint32_t i);

static struct { Class *c; Method *im, *r; } icache[256];
static uint64_t last_key_pump_ms;
static unsigned tick_cnt;
Method *jtr_m[8]; unsigned jtr_off[8]; int jtr_n; ref_t jtr_exc;   /* where the last exception was thrown / unwound (printed if uncaught) */

void root_push(ref_t *p) { if (nroots >= 64) die("root stack overflow"); roots[nroots++] = p; }
void root_pop(int n) { nroots -= n; }
void interp_reset(void) {
    memset(intern_tab, 0, sizeof intern_tab);
    memset(icache, 0, sizeof icache);
    memset(jtr_m, 0, sizeof jtr_m);
    memset(jtr_off, 0, sizeof jtr_off);
    jtr_n = 0; jtr_exc = 0;
    last_key_pump_ms = 0;
    tick_cnt = 0;
    nroots = 0; oom_obj = 0;
    memset(&vm, 0, sizeof vm);
}

void plat_yield_ms(uint32_t ms);
uint64_t plat_time_ms(void);
int run_top(Method *m, slot_t *base);
void n_cls_ctor0(slot_t *a);
void vm_enum_roots(void) {
    thread_enum_roots();
    gc_mark_range((const uint32_t *)vm.stack, (const uint32_t *)vm.sp);
    gc_mark_word(vm.exc);
    gc_mark_word(oom_obj);
    gc_mark_word(jtr_exc);
    for (int i = 0; i < nroots; i++) gc_mark_word(*roots[i]);
    gc_mark_range(intern_tab, intern_tab + INTERN_SIZE);
    for (int h = 0; h < CLASS_TABLE_SIZE; h++)
        for (Class *c = class_table[h]; c; c = c->hnext) {
            if (c->statics) gc_mark_range((const uint32_t *)c->statics, (const uint32_t *)(c->statics + c->nstatics));
            gc_mark_word(c->mirror);
        }
}

/* ------------------------------------------------------------------ */
static void vm_oom(void) { vm.exc = oom_obj; }

extern void diag_set_err_ex(const char *s, int prio);
extern void diag_fmt_compact(const char *cls, const char *msg, char *out, int cap);
extern void diag_log_file(const char *line);
void vm_throw(const char *cls, const char *msg) {
    if (cls) {
        char db[96];
        diag_fmt_compact(cls, msg ? msg : "", db, sizeof db);
        diag_set_err_ex(db, 0);
        char full[256];
        const char *cc = (cur_thread && cur_thread->cur && cur_thread->cur->cls) ? cur_thread->cur->cls->name : "?";
        const char *cm = (cur_thread && cur_thread->cur && cur_thread->cur->name) ? cur_thread->cur->name : "?";
        snprintf(full, sizeof full, "T%d %s.%s -> %s: %s", cur_thread ? cur_thread->tid : 0, cc, cm, cls, msg ? msg : "");
        diag_log_file(full);
    }
    Class *k = class_load(cls);
    if (!k) die("exception class %s missing from runtime", cls);
    if (class_init(k)) return;
    ref_t o = heap_alloc(k, 0);
    if (!o) { vm_oom(); return; }
    vm.exc = o;
    if (msg) {
        ref_t s = str_new_utf8(msg);
        if (s) OW(vm.exc)[vm.fld_thr_msg] = s;
    }
}

static ref_t cp_str(Class *c, unsigned idx) {
    if (c->cp_res[idx]) return c->cp_res[idx];
    ref_t s = str_new_utf8((const char *)R2P(c->cp_a[c->cp_a[idx]]));
    if (!s) { vm_oom(); return 0; }
    s = str_intern(s);
    c->cp_res[idx] = s;
    return s;
}

static Class *resolve_class(Class *c, unsigned idx) {
    if (c->cp_res[idx]) return R2P(c->cp_res[idx]);
    const char *n = cp_class_name(c, idx);
    Class *k = class_load(n);
    if (!k) { if (!vm.exc) vm_throw("java/lang/NoClassDefFoundError", n); return NULL; }
    c->cp_res[idx] = P2R(k);
    return k;
}

static const char *nat_name(Class *c, unsigned nat) { return (const char *)R2P(c->cp_a[c->cp_a[nat]]); }
static const char *nat_desc(Class *c, unsigned nat) { return (const char *)R2P(c->cp_a[c->cp_b[nat]]); }

static Field *resolve_field(Class *c, unsigned idx) {
    if (c->cp_res[idx]) return R2P(c->cp_res[idx]);
    Class *k = resolve_class(c, c->cp_a[idx]);
    if (!k) return NULL;
    Field *f = class_find_field(k, nat_name(c, c->cp_b[idx]), nat_desc(c, c->cp_b[idx]));
    if (!f) { char b[200]; snprintf(b, sizeof b, "%s.%s", k->name, nat_name(c, c->cp_b[idx])); vm_throw("java/lang/NoSuchFieldError", b); return NULL; }
    c->cp_res[idx] = P2R(f);
    return f;
}

static Method *resolve_method(Class *c, unsigned idx) {
    if (c->cp_res[idx]) return R2P(c->cp_res[idx]);
    Class *k = resolve_class(c, c->cp_a[idx]);
    if (!k) return NULL;
    Method *m = class_find_method(k, nat_name(c, c->cp_b[idx]), nat_desc(c, c->cp_b[idx]));
    if (!m) { char b[300]; snprintf(b, sizeof b, "%s.%s%s", k->name, nat_name(c, c->cp_b[idx]), nat_desc(c, c->cp_b[idx])); vm_throw("java/lang/NoSuchMethodError", b); return NULL; }
    c->cp_res[idx] = P2R(m);
    return m;
}

static Method *find_impl(Class *c, Method *im) {
    unsigned h = ((P2R(c) >> 4) ^ (P2R(im) >> 3)) & 255;
    if (icache[h].c == c && icache[h].im == im) return icache[h].r;
    for (Class *k = c; k; k = k->super)
        for (int i = 0; i < k->nmethods; i++) {
            Method *m = &k->methods[i];
            if (!(m->access & (ACC_STATIC | ACC_ABSTRACT | ACC_PRIVATE)) && !strcmp(m->name, im->name) && !strcmp(m->desc, im->desc)) {
                icache[h].c = c; icache[h].im = im; icache[h].r = m;
                return m;
            }
        }
    return NULL;
}

int class_init(Class *c) {
    if (c->state == ST_INITED || c->state == ST_INITING) return 0;
    if (c->state == ST_ERROR) { vm_throw("java/lang/NoClassDefFoundError", c->name); return 1; }
    if (c->super && class_init(c->super)) { c->state = ST_ERROR; return 1; }
    c->state = ST_INITING;
    for (int i = 0; i < c->nfields; i++) {
        Field *f = &c->fields[i];
        if ((f->access & ACC_STATIC) && f->cval) {
            slot_t *p = c->statics + f->slot;
            unsigned t = c->cp_tag[f->cval];
            if (t == CP_STRING) { ref_t s = cp_str(c, f->cval); if (!s) { c->state = ST_ERROR; return 1; } *p = (slot_t)s; }
            else { p[0] = (slot_t)c->cp_a[f->cval]; if (f->size == 2) p[1] = (slot_t)c->cp_b[f->cval]; }
        }
    }
    for (int i = 0; i < c->nmethods; i++) {
        Method *m = &c->methods[i];
        if (!strcmp(m->name, "<clinit>")) {
            if (vm_call(m, NULL, 0, NULL)) { c->state = ST_ERROR; return 1; }
            break;
        }
    }
    c->state = ST_INITED;
    return 0;
}

/* ------------------------------------------------------------------ */
static inline int64_t ld64(const slot_t *p) { return (int64_t)(((uint64_t)(uint32_t)p[1] << 32) | (uint32_t)p[0]); }
static inline void st64(slot_t *p, int64_t v) { p[0] = (slot_t)(uint32_t)v; p[1] = (slot_t)(uint32_t)((uint64_t)v >> 32); }
static inline float ldf(const slot_t *p) { union { int32_t i; float f; } u; u.i = p[0]; return u.f; }
static inline void stf(slot_t *p, float f) { union { int32_t i; float f; } u; u.f = f; p[0] = u.i; }
static inline double ldd(const slot_t *p) { union { int64_t i; double d; } u; u.i = ld64(p); return u.d; }
static inline void std_(slot_t *p, double d) { union { int64_t i; double d; } u; u.d = d; st64(p, u.i); }

static int32_t f2i(float f) { if (f != f) return 0; if (f >= 2147483648.0f) return INT32_MAX; if (f <= -2147483648.0f) return INT32_MIN; return (int32_t)f; }
static int64_t f2l(float f) { if (f != f) return 0; if (f >= 9223372036854775808.0f) return INT64_MAX; if (f <= -9223372036854775808.0f) return INT64_MIN; return (int64_t)f; }
static int32_t d2i(double f) { if (f != f) return 0; if (f >= 2147483648.0) return INT32_MAX; if (f <= -2147483648.0) return INT32_MIN; return (int32_t)f; }
static int64_t d2l(double f) { if (f != f) return 0; if (f >= 9223372036854775808.0) return INT64_MAX; if (f <= -9223372036854775808.0) return INT64_MIN; return (int64_t)f; }

static ref_t multi_array(Class *ac, const int32_t *dims, int n) {
    ref_t a = heap_alloc(ac, dims[0]);
    if (!a || n == 1) return a;
    root_push(&a);
    for (int i = 0; i < dims[0]; i++) {
        ref_t sub = multi_array(ac->elem, dims + 1, n - 1);
        if (!sub) { root_pop(1); return 0; }
        OW(a)[2 + i] = sub;
    }
    root_pop(1);
    return a;
}

#define CLS(o) ((Class *)R2P(OW(o)[0]))

extern int main_thread_failed;
void thread_uncaught(JThread *t, ref_t exc);

/* length of the opcodes in jz_hw[] */
#define JZLEN(op) ((op) == 0x11 || (op) == 0x84 || ((op) >= 0x99 && (op) <= 0xa7) || (op) == 0xc6 || (op) == 0xc7 ? 3 : \
    ((op) == 0x10 || (op) == 0x15 || (op) == 0x17 || (op) == 0x19 || (op) == 0x36 || (op) == 0x38 || (op) == 0x3a) ? 2 : 1)

#ifdef JZ_PROF
uint64_t plat_time_ms(void);
struct pn_ent { Method *m; unsigned ms, n; };
struct pn_ent pn_tab[512];
static void prof_nat(Method *m, unsigned ms) {
    unsigned h = (unsigned)(((uintptr_t)m >> 3) * 2654435761u) & 511;
    for (int k = 0; k < 512; k++, h = (h + 1) & 511) {
        if (pn_tab[h].m == m) { pn_tab[h].ms += ms; pn_tab[h].n++; return; }
        if (!pn_tab[h].m) { pn_tab[h].m = m; pn_tab[h].ms = ms; pn_tab[h].n = 1; return; }
    }
}
#endif

#ifdef JZ_PROF
extern uint32_t jz_prof_hist[256];
struct mt_ent { Method *m; unsigned calls, sw, hw, ms; };
struct mt_ent mt_tab[2048];
static unsigned ps_last;
#define PSAMP() do { unsigned t_ = (unsigned)plat_time_ms(); if (t_ != ps_last) { if (ps_last && (uintptr_t)cur > 4096) mt_get(cur)->ms += t_ - ps_last; ps_last = t_; } } while (0)
static struct mt_ent *mt_get(Method *m) {
    unsigned h = (unsigned)(((uintptr_t)m >> 3) * 2654435761u) & 2047;
    for (int k = 0; k < 2048; k++, h = (h + 1) & 2047) {
        if (mt_tab[h].m == m) return &mt_tab[h];
        if (!mt_tab[h].m) { mt_tab[h].m = m; return &mt_tab[h]; }
    }
    return &mt_tab[0];
}
#endif
static int run(Method *m, slot_t *base, int top) {
    Method *cur = top ? (Method *)(uintptr_t)THREAD_ENTRY : NULL;
    slot_t *fp = base, *sp = base + m->nargs;
    uint8_t *pc = NULL;
    Class *cc = NULL;
    int jzre = 0;

#define U1(o) (pc[o])
#define U2(o) ((unsigned)(pc[o] << 8 | pc[(o) + 1]))
#define S2(o) ((int16_t)U2(o))
#define S4(p) ((int32_t)((uint32_t)(p)[0] << 24 | (uint32_t)(p)[1] << 16 | (uint32_t)(p)[2] << 8 | (p)[3]))
#define PUSH(v) (*sp++ = (slot_t)(v))
#define POP_(s) (*--(s))
#define SYNC() (vm.sp = sp)
#define THROW(c, msg) do { SYNC(); vm_throw(c, msg); goto exception; } while (0)
#define NPE() THROW("java/lang/NullPointerException", NULL)
extern void diag_pump_keys(void);
extern uint64_t plat_time_ms(void);
#define TICK() do { if (--vm.slice <= 0) { vm.slice = 2000; if ((++tick_cnt & 3u) == 0u) { uint64_t now_ = plat_time_ms(); if (now_ - last_key_pump_ms >= 8) { last_key_pump_ms = now_; diag_pump_keys(); } } if (nthreads_alive > 1) vm.sw = 1; } } while (0)
/* Backward branch taken: if the loop body is pure hardware-runnable bytecode, let the Jazelle hardware run it. */
#ifdef JZ_PROF
#define JZP() do { if ((uintptr_t)cur > 4096) mt_get(cur)->hw++; } while (0)
#else
#define JZP() do {} while (0)
#define PSAMP() do {} while (0)
#endif
#define JZRUN() do { JZP(); \
        int jx = jz_exec(&cur, &fp, &sp, &pc); cc = cur->cls; \
        if (jx < 0x100) { \
            SYNC(); \
            if (jx == 0) NPE(); \
            else if (jx == 4) THROW("java/lang/ArrayIndexOutOfBoundsException", NULL); \
            else THROW("java/lang/InternalError", "unexpected Jazelle exception"); \
        } \
        jzre = (jz_mode == 2); \
    } while (0)
#define JZLOOP(from) do { if (jz_mode && jz_loop(cur, pc, (from))) JZRUN(); } while (0)
#define JMP() do { int d_ = S2(1); if (d_ < 0) { const uint8_t *f_ = pc; pc += d_; TICK(); PSAMP(); JZLOOP(f_); } else pc += d_; } while (0)
#define LOAD_THREAD(nt) do { cur_thread = (nt); if (cur_thread->state == TS_MONBLOCK) cur_thread->state = TS_RUN; \
        cur = cur_thread->cur; fp = cur_thread->fp; sp = cur_thread->sp; pc = cur_thread->pc; cc = cur->cls; \
        vm.stack = cur_thread->stack; vm.stack_end = cur_thread->stack_end; vm.sp = sp; } while (0)

    goto do_invoke;

    for (;;) {
        if (vm.sw) {
            vm.sw = 0;
            if (top) {
                JThread *t = cur_thread;
                if (t->state != TS_FREE) { t->cur = cur; t->fp = fp; t->sp = sp; t->pc = pc; }
                JThread *nt = sched_next();
                if (!nt) return main_thread_failed;
                LOAD_THREAD(nt);
            }
        }
        if (jzre) { jzre = 0; if (cur->jz == 1 && jz_ready_end(pc, cur->code + cur->code_len)) JZRUN(); }
#ifdef JZ_PROF
        jz_prof_hist[*pc]++;
        if ((uintptr_t)cur > 4096) { static Method *lm_; static struct mt_ent *le_; if (cur != lm_) { le_ = mt_get(cur); lm_ = cur; } le_->sw++; }
#endif
        switch (*pc) {
        case 0x00: pc++; break;
        case 0x01: PUSH(0); pc++; break;
        case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07: case 0x08:
            PUSH((int)*pc - 3); pc++; break;
        case 0x09: case 0x0a: st64(sp, *pc - 0x09); sp += 2; pc++; break;
        case 0x0b: case 0x0c: case 0x0d: stf(sp, (float)(*pc - 0x0b)); sp++; pc++; break;
        case 0x0e: case 0x0f: std_(sp, (double)(*pc - 0x0e)); sp += 2; pc++; break;
        case 0x10: PUSH((int8_t)U1(1)); pc += 2; break;
        case 0x11: PUSH(S2(1)); pc += 3; break;
        case 0x12: case 0x13: {
            unsigned idx = *pc == 0x12 ? U1(1) : U2(1);
            switch (cc->cp_tag[idx]) {
            case CP_INT: case CP_FLOAT: PUSH(cc->cp_a[idx]); break;
            case CP_STRING: { SYNC(); ref_t s = cp_str(cc, idx); if (!s) goto exception; PUSH(s); break; }
            case CP_CLASS: { SYNC(); Class *k = resolve_class(cc, idx); if (!k) goto exception;
                             ref_t mr = class_mirror(k); if (!mr) { vm_oom(); goto exception; } PUSH(mr); break; }
            default: THROW("java/lang/InternalError", "unsupported ldc constant");
            }
            pc += *pc == 0x12 ? 2 : 3; break; }
        case 0x14: { unsigned idx = U2(1); sp[0] = (slot_t)cc->cp_a[idx]; sp[1] = (slot_t)cc->cp_b[idx]; sp += 2; pc += 3; break; }
        case 0x15: case 0x17: case 0x19: PUSH(fp[U1(1)]); pc += 2; break;
        case 0x16: case 0x18: sp[0] = fp[U1(1)]; sp[1] = fp[U1(1) + 1]; sp += 2; pc += 2; break;
        case 0x1a: case 0x1b: case 0x1c: case 0x1d: PUSH(fp[*pc - 0x1a]); pc++; break;
        case 0x1e: case 0x1f: case 0x20: case 0x21: { int i = *pc - 0x1e; sp[0] = fp[i]; sp[1] = fp[i + 1]; sp += 2; pc++; break; }
        case 0x22: case 0x23: case 0x24: case 0x25: PUSH(fp[*pc - 0x22]); pc++; break;
        case 0x26: case 0x27: case 0x28: case 0x29: { int i = *pc - 0x26; sp[0] = fp[i]; sp[1] = fp[i + 1]; sp += 2; pc++; break; }
        case 0x2a: case 0x2b: case 0x2c: case 0x2d: PUSH(fp[*pc - 0x2a]); pc++; break;

#define ALOAD(OP, TYPE, PUSHEXPR, SZ) \
        case OP: { ref_t a = (ref_t)sp[-2]; int32_t i = sp[-1]; if (!a) NPE(); \
            if ((uint32_t)i >= OW(a)[1]) { char b[64]; snprintf(b, sizeof b, "Index %d out of bounds for length %u", i, OW(a)[1]); \
                THROW("java/lang/ArrayIndexOutOfBoundsException", b); } \
            TYPE v = ((TYPE *)(OW(a) + 2))[i]; sp -= 2; PUSHEXPR; pc++; break; }
        ALOAD(0x2e, int32_t, PUSH(v), 4)
        ALOAD(0x30, int32_t, PUSH(v), 4)
        ALOAD(0x32, uint32_t, PUSH(v), 4)
        ALOAD(0x33, int8_t, PUSH(v), 1)
        ALOAD(0x34, uint16_t, PUSH(v), 2)
        ALOAD(0x35, int16_t, PUSH(v), 2)
        case 0x2f: case 0x31: { ref_t a = (ref_t)sp[-2]; int32_t i = sp[-1]; if (!a) NPE();
            if ((uint32_t)i >= OW(a)[1]) { char b[64]; snprintf(b, sizeof b, "Index %d out of bounds for length %u", i, OW(a)[1]);
                THROW("java/lang/ArrayIndexOutOfBoundsException", b); }
            const uint32_t *e = OW(a) + 2 + 2 * i; sp -= 2; sp[0] = (slot_t)e[0]; sp[1] = (slot_t)e[1]; sp += 2; pc++; break; }

        case 0x36: case 0x38: case 0x3a: fp[U1(1)] = POP_(sp); pc += 2; break;
        case 0x37: case 0x39: sp -= 2; fp[U1(1)] = sp[0]; fp[U1(1) + 1] = sp[1]; pc += 2; break;
        case 0x3b: case 0x3c: case 0x3d: case 0x3e: fp[*pc - 0x3b] = POP_(sp); pc++; break;
        case 0x3f: case 0x40: case 0x41: case 0x42: { int i = *pc - 0x3f; sp -= 2; fp[i] = sp[0]; fp[i + 1] = sp[1]; pc++; break; }
        case 0x43: case 0x44: case 0x45: case 0x46: fp[*pc - 0x43] = POP_(sp); pc++; break;
        case 0x47: case 0x48: case 0x49: case 0x4a: { int i = *pc - 0x47; sp -= 2; fp[i] = sp[0]; fp[i + 1] = sp[1]; pc++; break; }
        case 0x4b: case 0x4c: case 0x4d: case 0x4e: fp[*pc - 0x4b] = POP_(sp); pc++; break;

#define ASTORE_CHECK() \
            ref_t a = (ref_t)sp[-3]; int32_t i = sp[-2]; if (!a) NPE(); \
            if ((uint32_t)i >= OW(a)[1]) { char b[64]; snprintf(b, sizeof b, "Index %d out of bounds for length %u", i, OW(a)[1]); \
                THROW("java/lang/ArrayIndexOutOfBoundsException", b); }
        case 0x4f: case 0x51: { ASTORE_CHECK() ((int32_t *)(OW(a) + 2))[i] = sp[-1]; sp -= 3; pc++; break; }
        case 0x50: case 0x52: { ref_t a = (ref_t)sp[-4]; int32_t i = sp[-3]; if (!a) NPE();
            if ((uint32_t)i >= OW(a)[1]) { char b[64]; snprintf(b, sizeof b, "Index %d out of bounds for length %u", i, OW(a)[1]);
                THROW("java/lang/ArrayIndexOutOfBoundsException", b); }
            uint32_t *e = OW(a) + 2 + 2 * i; e[0] = (uint32_t)sp[-2]; e[1] = (uint32_t)sp[-1]; sp -= 4; pc++; break; }
        case 0x53: { ASTORE_CHECK() ref_t v = (ref_t)sp[-1];
            if (v && !class_assignable(CLS(v), CLS(a)->elem)) THROW("java/lang/ArrayStoreException", CLS(v)->name);
            OW(a)[2 + i] = v; sp -= 3; pc++; break; }
        case 0x54: { ASTORE_CHECK() ((int8_t *)(OW(a) + 2))[i] = (int8_t)sp[-1]; sp -= 3; pc++; break; }
        case 0x55: case 0x56: { ASTORE_CHECK() ((int16_t *)(OW(a) + 2))[i] = (int16_t)sp[-1]; sp -= 3; pc++; break; }

        case 0x57: sp--; pc++; break;
        case 0x58: sp -= 2; pc++; break;
        case 0x59: sp[0] = sp[-1]; sp++; pc++; break;
        case 0x5a: { slot_t v1 = sp[-1], v2 = sp[-2]; sp[-2] = v1; sp[-1] = v2; sp[0] = v1; sp++; pc++; break; }
        case 0x5b: { slot_t v1 = sp[-1], v2 = sp[-2], v3 = sp[-3]; sp[-3] = v1; sp[-2] = v3; sp[-1] = v2; sp[0] = v1; sp++; pc++; break; }
        case 0x5c: sp[0] = sp[-2]; sp[1] = sp[-1]; sp += 2; pc++; break;
        case 0x5d: { slot_t v1 = sp[-1], v2 = sp[-2], v3 = sp[-3]; sp[-3] = v2; sp[-2] = v1; sp[-1] = v3; sp[0] = v2; sp[1] = v1; sp += 2; pc++; break; }
        case 0x5e: { slot_t v1 = sp[-1], v2 = sp[-2], v3 = sp[-3], v4 = sp[-4];
            sp[-4] = v2; sp[-3] = v1; sp[-2] = v4; sp[-1] = v3; sp[0] = v2; sp[1] = v1; sp += 2; pc++; break; }
        case 0x5f: { slot_t t = sp[-1]; sp[-1] = sp[-2]; sp[-2] = t; pc++; break; }

        case 0x60: sp[-2] = (int32_t)((uint32_t)sp[-2] + (uint32_t)sp[-1]); sp--; pc++; break;
        case 0x61: st64(sp - 4, (int64_t)((uint64_t)ld64(sp - 4) + (uint64_t)ld64(sp - 2))); sp -= 2; pc++; break;
        case 0x62: stf(sp - 2, ldf(sp - 2) + ldf(sp - 1)); sp--; pc++; break;
        case 0x63: std_(sp - 4, ldd(sp - 4) + ldd(sp - 2)); sp -= 2; pc++; break;
        case 0x64: sp[-2] = (int32_t)((uint32_t)sp[-2] - (uint32_t)sp[-1]); sp--; pc++; break;
        case 0x65: st64(sp - 4, (int64_t)((uint64_t)ld64(sp - 4) - (uint64_t)ld64(sp - 2))); sp -= 2; pc++; break;
        case 0x66: stf(sp - 2, ldf(sp - 2) - ldf(sp - 1)); sp--; pc++; break;
        case 0x67: std_(sp - 4, ldd(sp - 4) - ldd(sp - 2)); sp -= 2; pc++; break;
        case 0x68: sp[-2] = (int32_t)((uint32_t)sp[-2] * (uint32_t)sp[-1]); sp--; pc++; break;
        case 0x69: st64(sp - 4, (int64_t)((uint64_t)ld64(sp - 4) * (uint64_t)ld64(sp - 2))); sp -= 2; pc++; break;
        case 0x6a: stf(sp - 2, ldf(sp - 2) * ldf(sp - 1)); sp--; pc++; break;
        case 0x6b: std_(sp - 4, ldd(sp - 4) * ldd(sp - 2)); sp -= 2; pc++; break;
        case 0x6c: { int32_t b = sp[-1], a = sp[-2]; if (!b) THROW("java/lang/ArithmeticException", "/ by zero");
            sp[-2] = (b == -1) ? (int32_t)(0u - (uint32_t)a) : a / b; sp--; pc++; break; }
        case 0x6d: { int64_t b = ld64(sp - 2), a = ld64(sp - 4); if (!b) THROW("java/lang/ArithmeticException", "/ by zero");
            st64(sp - 4, (b == -1) ? (int64_t)(0ull - (uint64_t)a) : a / b); sp -= 2; pc++; break; }
        case 0x6e: stf(sp - 2, ldf(sp - 2) / ldf(sp - 1)); sp--; pc++; break;
        case 0x6f: std_(sp - 4, ldd(sp - 4) / ldd(sp - 2)); sp -= 2; pc++; break;
        case 0x70: { int32_t b = sp[-1], a = sp[-2]; if (!b) THROW("java/lang/ArithmeticException", "/ by zero");
            sp[-2] = (b == -1) ? 0 : a % b; sp--; pc++; break; }
        case 0x71: { int64_t b = ld64(sp - 2), a = ld64(sp - 4); if (!b) THROW("java/lang/ArithmeticException", "/ by zero");
            st64(sp - 4, (b == -1) ? 0 : a % b); sp -= 2; pc++; break; }
        case 0x72: stf(sp - 2, fmodf(ldf(sp - 2), ldf(sp - 1))); sp--; pc++; break;
        case 0x73: std_(sp - 4, fmod(ldd(sp - 4), ldd(sp - 2))); sp -= 2; pc++; break;
        case 0x74: sp[-1] = (int32_t)(0u - (uint32_t)sp[-1]); pc++; break;
        case 0x75: st64(sp - 2, (int64_t)(0ull - (uint64_t)ld64(sp - 2))); pc++; break;
        case 0x76: stf(sp - 1, -ldf(sp - 1)); pc++; break;
        case 0x77: std_(sp - 2, -ldd(sp - 2)); pc++; break;
        case 0x78: sp[-2] = (int32_t)((uint32_t)sp[-2] << (sp[-1] & 31)); sp--; pc++; break;
        case 0x79: st64(sp - 3, (int64_t)((uint64_t)ld64(sp - 3) << (sp[-1] & 63))); sp--; pc++; break;
        case 0x7a: sp[-2] = sp[-2] >> (sp[-1] & 31); sp--; pc++; break;
        case 0x7b: st64(sp - 3, ld64(sp - 3) >> (sp[-1] & 63)); sp--; pc++; break;
        case 0x7c: sp[-2] = (int32_t)((uint32_t)sp[-2] >> (sp[-1] & 31)); sp--; pc++; break;
        case 0x7d: st64(sp - 3, (int64_t)((uint64_t)ld64(sp - 3) >> (sp[-1] & 63))); sp--; pc++; break;
        case 0x7e: sp[-2] &= sp[-1]; sp--; pc++; break;
        case 0x7f: st64(sp - 4, ld64(sp - 4) & ld64(sp - 2)); sp -= 2; pc++; break;
        case 0x80: sp[-2] |= sp[-1]; sp--; pc++; break;
        case 0x81: st64(sp - 4, ld64(sp - 4) | ld64(sp - 2)); sp -= 2; pc++; break;
        case 0x82: sp[-2] ^= sp[-1]; sp--; pc++; break;
        case 0x83: st64(sp - 4, ld64(sp - 4) ^ ld64(sp - 2)); sp -= 2; pc++; break;
        case 0x84: fp[U1(1)] = (int32_t)((uint32_t)fp[U1(1)] + (uint32_t)(int32_t)(int8_t)U1(2)); pc += 3; break;
        case 0x85: { int32_t v = sp[-1]; st64(sp - 1, v); sp++; pc++; break; }
        case 0x86: stf(sp - 1, (float)sp[-1]); pc++; break;
        case 0x87: { double d = (double)sp[-1]; std_(sp - 1, d); sp++; pc++; break; }
        case 0x88: sp -= 2; sp[0] = (int32_t)(uint32_t)(uint64_t)ld64(sp); sp++; pc++; break;
        case 0x89: { float f = (float)ld64(sp - 2); sp -= 2; stf(sp, f); sp++; pc++; break; }
        case 0x8a: std_(sp - 2, (double)ld64(sp - 2)); pc++; break;
        case 0x8b: sp[-1] = f2i(ldf(sp - 1)); pc++; break;
        case 0x8c: { int64_t v = f2l(ldf(sp - 1)); st64(sp - 1, v); sp++; pc++; break; }
        case 0x8d: { double d = (double)ldf(sp - 1); std_(sp - 1, d); sp++; pc++; break; }
        case 0x8e: { int32_t v = d2i(ldd(sp - 2)); sp -= 2; PUSH(v); pc++; break; }
        case 0x8f: st64(sp - 2, d2l(ldd(sp - 2))); pc++; break;
        case 0x90: { float f = (float)ldd(sp - 2); sp -= 2; stf(sp, f); sp++; pc++; break; }
        case 0x91: sp[-1] = (int8_t)sp[-1]; pc++; break;
        case 0x92: sp[-1] = (uint16_t)sp[-1]; pc++; break;
        case 0x93: sp[-1] = (int16_t)sp[-1]; pc++; break;
        case 0x94: { int64_t b = ld64(sp - 2), a = ld64(sp - 4); sp -= 4; PUSH(a < b ? -1 : a > b ? 1 : 0); pc++; break; }
        case 0x95: case 0x96: { float b = ldf(sp - 1), a = ldf(sp - 2); sp -= 2;
            PUSH((a != a || b != b) ? (*pc == 0x95 ? -1 : 1) : a < b ? -1 : a > b ? 1 : 0); pc++; break; }
        case 0x97: case 0x98: { double b = ldd(sp - 2), a = ldd(sp - 4); sp -= 4;
            PUSH((a != a || b != b) ? (*pc == 0x97 ? -1 : 1) : a < b ? -1 : a > b ? 1 : 0); pc++; break; }
#define BR(cond) { sp -= 1; if (cond) { JMP(); } else pc += 3; break; }
        case 0x99: BR(sp[0] == 0)
        case 0x9a: BR(sp[0] != 0)
        case 0x9b: BR(sp[0] < 0)
        case 0x9c: BR(sp[0] >= 0)
        case 0x9d: BR(sp[0] > 0)
        case 0x9e: BR(sp[0] <= 0)
#define BR2(cond) { sp -= 2; if (cond) { JMP(); } else pc += 3; break; }
        case 0x9f: BR2(sp[0] == sp[1])
        case 0xa0: BR2(sp[0] != sp[1])
        case 0xa1: BR2(sp[0] < sp[1])
        case 0xa2: BR2(sp[0] >= sp[1])
        case 0xa3: BR2(sp[0] > sp[1])
        case 0xa4: BR2(sp[0] <= sp[1])
        case 0xa5: BR2(sp[0] == sp[1])
        case 0xa6: BR2(sp[0] != sp[1])
        case 0xa7: JMP(); break;
        case 0xa8: PUSH((pc + 3) - cur->code); pc += S2(1); break;
        case 0xa9: pc = cur->code + (uint32_t)fp[U1(1)]; break;
        case 0xaa: {
            uint32_t off = (uint32_t)(pc - cur->code);
            uint32_t pad = (off + 4) & ~3u;
            if (pad + 12u > cur->code_len) THROW("java/lang/InternalError", "bad tableswitch");
            const uint8_t *p = cur->code + pad;
            int32_t def = S4(p), lo = S4(p + 4), hi = S4(p + 8), v = POP_(sp);
            int64_t cnt = (int64_t)hi - (int64_t)lo + 1;
            if (cnt < 0 || pad + 12u + (uint64_t)cnt * 4u > cur->code_len) THROW("java/lang/InternalError", "bad tableswitch");
            int32_t delta = (v < lo || v > hi) ? def : S4(p + 12 + 4 * ((int64_t)v - (int64_t)lo));
            int64_t np = (int64_t)off + (int64_t)delta;
            if (np < 0 || (uint64_t)np >= cur->code_len) THROW("java/lang/InternalError", "bad tableswitch target");
            if (np < (int64_t)off) TICK();
            pc = cur->code + (uint32_t)np;
            break; }
        case 0xab: {
            uint32_t off = (uint32_t)(pc - cur->code);
            uint32_t pad = (off + 4) & ~3u;
            if (pad + 8u > cur->code_len) THROW("java/lang/InternalError", "bad lookupswitch");
            const uint8_t *p = cur->code + pad;
            int32_t def = S4(p), n = S4(p + 4), v = POP_(sp), jump = def;
            if (n < 0 || pad + 8u + (uint64_t)n * 8u > cur->code_len) THROW("java/lang/InternalError", "bad lookupswitch");
            for (int k = 0; k < n; k++) if (S4(p + 8 + 8 * k) == v) { jump = S4(p + 12 + 8 * k); break; }
            int64_t np = (int64_t)off + (int64_t)jump;
            if (np < 0 || (uint64_t)np >= cur->code_len) THROW("java/lang/InternalError", "bad lookupswitch target");
            if (np < (int64_t)off) TICK();
            pc = cur->code + (uint32_t)np;
            break; }
        case 0xac: case 0xad: case 0xae: case 0xaf: case 0xb0: case 0xb1: goto do_return;

        case 0xb2: case 0xb3: {
            SYNC();
            Field *f = resolve_field(cc, U2(1)); if (!f) goto exception;
            if (f->cls->state != ST_INITED && f->cls->state != ST_INITING) { if (class_init(f->cls)) goto exception; }
            if (jz_mode == 2 && jz_quick_static(pc, f, *pc == 0xb3)) continue;
            slot_t *p = f->cls->statics + f->slot;
            if (*pc == 0xb2) { sp[0] = p[0]; if (f->size == 2) sp[1] = p[1]; sp += f->size; }
            else { sp -= f->size; p[0] = sp[0]; if (f->size == 2) p[1] = sp[1]; }
            pc += 3; break; }
        case 0xb4: {
            SYNC();
            Field *f = resolve_field(cc, U2(1)); if (!f) goto exception;
            ref_t o = (ref_t)sp[-1]; if (!o) NPE();
            if (jz_mode && jz_hw[0xb4] && jz_hw[0xe0] && f->size == 1 && f->slot < 65536) { jz_quicken((uint8_t *)pc, (uint32_t)f->slot, 0); continue; }
            sp--; sp[0] = (slot_t)OW(o)[f->slot]; if (f->size == 2) sp[1] = (slot_t)OW(o)[f->slot + 1]; sp += f->size;
            pc += 3; break; }
        case 0xe0: { ref_t o = (ref_t)sp[-1]; if (!o) NPE(); sp[-1] = (slot_t)OW(o)[pc[1] | pc[2] << 8]; pc += 3; break; }
        case 0xe1: { ref_t o = (ref_t)sp[-2]; if (!o) NPE(); OW(o)[pc[1] | pc[2] << 8] = (uint32_t)sp[-1]; sp -= 2; pc += 3; break; }
        case 0xe2: PUSH(*(slot_t *)jz_stat[pc[1] | pc[2] << 8]); pc += 3; break;
        case 0xe3: sp--; *(slot_t *)jz_stat[pc[1] | pc[2] << 8] = sp[0]; pc += 3; break;
        case 0xe4: { SYNC(); m = jz_meth[pc[1] | pc[2] << 8];
            if (!(m->access & ACC_STATIC) && !sp[-m->nargs]) NPE();
            goto do_invoke; }
        case 0xe5: { SYNC(); m = jz_meth[pc[1] | pc[2] << 8];
            ref_t r = (ref_t)sp[-m->nargs]; if (!r) NPE();
            m = CLS(r)->vtable[m->vindex];
            goto do_invoke; }
        case 0xb5: {
            SYNC();
            Field *f = resolve_field(cc, U2(1)); if (!f) goto exception;
            ref_t o = (ref_t)sp[-1 - f->size]; if (!o) NPE();
            if (jz_mode && jz_hw[0xb5] && jz_hw[0xe1] && f->size == 1 && f->slot < 65536) { jz_quicken((uint8_t *)pc, (uint32_t)f->slot, 1); continue; }
            OW(o)[f->slot] = (uint32_t)sp[-f->size]; if (f->size == 2) OW(o)[f->slot + 1] = (uint32_t)sp[-1];
            sp -= 1 + f->size; pc += 3; break; }

        case 0xb6: {
            SYNC(); m = resolve_method(cc, U2(1)); if (!m) goto exception;
            ref_t r = (ref_t)sp[-m->nargs]; if (!r) NPE();
            if (m->vindex >= 0 && jz_mode == 2 && jz_quick_invoke(pc, m, 1)) continue;
            if (m->vindex >= 0) m = CLS(r)->vtable[m->vindex];
            else if (m->access & ACC_ABSTRACT) {
                Method *im = m; m = find_impl(CLS(r), im);
                if (!m) THROW("java/lang/AbstractMethodError", im->name);
            }
            goto do_invoke; }
        case 0xb7: {
            SYNC(); m = resolve_method(cc, U2(1)); if (!m) goto exception;
            ref_t r = (ref_t)sp[-m->nargs]; if (!r) NPE();
            if (jz_mode == 2 && jz_quick_invoke(pc, m, 0)) continue;
            goto do_invoke; }
        case 0xb8: {
            SYNC(); m = resolve_method(cc, U2(1)); if (!m) goto exception;
            if (m->cls->state != ST_INITED && m->cls->state != ST_INITING) { if (class_init(m->cls)) goto exception; }
            if (jz_mode == 2 && m->cls->state == ST_INITED && jz_quick_invoke(pc, m, 0)) continue;
            goto do_invoke; }
        case 0xb9: {
            SYNC(); Method *im = resolve_method(cc, U2(1)); if (!im) goto exception;
            ref_t r = (ref_t)sp[-im->nargs]; if (!r) NPE();
            m = find_impl(CLS(r), im);
            if (!m) THROW("java/lang/AbstractMethodError", im->name);
            goto do_invoke; }
        case 0xba: THROW("java/lang/InternalError", "invokedynamic not supported");

        case 0xbb: {
            SYNC(); Class *k = resolve_class(cc, U2(1)); if (!k) goto exception;
            if (k->state != ST_INITED && k->state != ST_INITING) { if (class_init(k)) goto exception; }
            if (k->access & (ACC_ABSTRACT | ACC_INTERFACE)) THROW("java/lang/InstantiationError", k->name);
            ref_t o = heap_alloc(k, 0); if (!o) { vm_oom(); goto exception; }
            PUSH(o); pc += 3; break; }
        case 0xbc: {
            int32_t n = sp[-1]; if (n < 0) THROW("java/lang/NegativeArraySizeException", NULL);
            unsigned at = U1(1);
            if (at < 4 || at > 11 || !vm.prim_arr[at]) THROW("java/lang/InternalError", "bad newarray type");
            SYNC(); ref_t a = heap_alloc(vm.prim_arr[at], n); if (!a) { vm_oom(); goto exception; }
            sp[-1] = (slot_t)a; pc += 2; break; }
        case 0xbd: {
            SYNC(); Class *k = resolve_class(cc, U2(1)); if (!k) goto exception;
            int32_t n = sp[-1]; if (n < 0) THROW("java/lang/NegativeArraySizeException", NULL);
            ref_t a = heap_alloc(class_array_of(k), n); if (!a) { vm_oom(); goto exception; }
            sp[-1] = (slot_t)a; pc += 3; break; }
        case 0xbe: { ref_t a = (ref_t)sp[-1]; if (!a) NPE(); sp[-1] = (slot_t)OW(a)[1]; pc++; break; }
        case 0xbf: { ref_t e = (ref_t)sp[-1]; if (!e) NPE(); vm.exc = e; goto exception; }
        case 0xc0: {
            SYNC(); Class *k = resolve_class(cc, U2(1)); if (!k) goto exception;
            ref_t o = (ref_t)sp[-1];
            if (o && !class_assignable(CLS(o), k)) THROW("java/lang/ClassCastException", CLS(o)->name);
            pc += 3; break; }
        case 0xc1: {
            SYNC(); Class *k = resolve_class(cc, U2(1)); if (!k) goto exception;
            ref_t o = (ref_t)sp[-1];
            sp[-1] = o && class_assignable(CLS(o), k); pc += 3; break; }
        case 0xc2: { ref_t o = (ref_t)sp[-1]; if (!o) NPE();
            if (mon_try_enter(o)) { sp--; pc++; }
            else {
                if (!top) THROW("java/lang/IllegalMonitorStateException", "monitor contention outside the scheduler");
                cur_thread->state = TS_MONBLOCK; cur_thread->blocked_on = o; vm.sw = 1;
            }
            break; }
        case 0xc3: { ref_t o = (ref_t)sp[-1]; if (!o) NPE();
            if (mon_exit(o) < 0) THROW("java/lang/IllegalMonitorStateException", "current thread not owner");
            sp--; pc++; break; }
        case 0xc4: {
            unsigned op = pc[1], idx = U2(2);
            switch (op) {
            case 0x15: case 0x17: case 0x19: PUSH(fp[idx]); pc += 4; break;
            case 0x16: case 0x18: sp[0] = fp[idx]; sp[1] = fp[idx + 1]; sp += 2; pc += 4; break;
            case 0x36: case 0x38: case 0x3a: fp[idx] = POP_(sp); pc += 4; break;
            case 0x37: case 0x39: sp -= 2; fp[idx] = sp[0]; fp[idx + 1] = sp[1]; pc += 4; break;
            case 0x84: fp[idx] = (int32_t)((uint32_t)fp[idx] + (uint32_t)(int32_t)(int16_t)U2(4)); pc += 6; break;
            case 0xa9: pc = cur->code + (uint32_t)fp[idx]; break;
            default: THROW("java/lang/InternalError", "bad wide");
            }
            break; }
        case 0xc5: {
            SYNC(); Class *k = resolve_class(cc, U2(1)); if (!k) goto exception;
            int nd = U1(3); int32_t dims[16];
            if (nd > 16) THROW("java/lang/InternalError", "too many dimensions");
            for (int d = 0; d < nd; d++) { dims[d] = sp[-nd + d]; if (dims[d] < 0) THROW("java/lang/NegativeArraySizeException", NULL); }
            sp -= nd;
            ref_t a = multi_array(k, dims, nd); if (!a) { vm_oom(); goto exception; }
            PUSH(a); pc += 4; break; }
        case 0xc6: sp--; if (sp[0] == 0) { JMP(); } else pc += 3; break;
        case 0xc7: sp--; if (sp[0] != 0) { JMP(); } else pc += 3; break;
        case 0xc8: { int32_t d = S4(pc + 1); if (d < 0) TICK(); pc += d; break; }
        case 0xc9: PUSH((pc + 5) - cur->code); pc += S4(pc + 1); break;
        default: {
            char b[48]; snprintf(b, sizeof b, "bad opcode 0x%02x", *pc);
            THROW("java/lang/InternalError", b); }
        }
        continue;

    do_invoke:
        TICK(); PSAMP();
#ifdef JZ_PROF
        mt_get(m)->calls++;
#endif
        if (m->access & ACC_NATIVE) {
            if (m->native == n_cls_ctor0) {
                SYNC();
                Class *kc = R2P(OW((ref_t)sp[-2])[vm.fld_cls_handle]);
                Method *ct = NULL;
                for (int ci = 0; ci < kc->nmethods; ci++) {
                    Method *cm = &kc->methods[ci];
                    if (!(cm->access & ACC_STATIC) && !strcmp(cm->name, "<init>") && !strcmp(cm->desc, "()V")) { ct = cm; break; }
                }
                if (!ct) { vm_throw("java/lang/InstantiationException", kc->name); goto exception; }
                sp[-2] = sp[-1]; sp--; m = ct;
                goto do_invoke;
            }
            if (!m->native) { SYNC(); vm_throw("java/lang/UnsatisfiedLinkError", m->name); goto exception; }
            SYNC();
#ifdef JZ_PROF
            { uint64_t t0_ = plat_time_ms(); m->native(sp - m->nargs); ps_last = (unsigned)plat_time_ms(); prof_nat(m, (unsigned)(ps_last - t0_)); }
#else
            m->native(sp - m->nargs);
#endif
            if (vm.retry) {
                vm.retry = 0;
                if (!top && cur_thread->state == TS_SLEEP && cur_thread->wait_phase == 3) {   /* sleep inside a nested call (constructor via newInstance, static init): wait it out here */
                    uint64_t now_;
                    while ((now_ = plat_time_ms()) < cur_thread->wake_ms) plat_yield_ms((uint32_t)(cur_thread->wake_ms - now_ > 20 ? 20 : cur_thread->wake_ms - now_));
                    cur_thread->state = TS_RUN; cur_thread->wake_ms = 0; vm.sw = 0;
                    continue;
                }
                if (!top) { cur_thread->state = TS_RUN; cur_thread->wait_phase = 0; cur_thread->blocked_on = 0; cur_thread->wake_ms = 0; vm_throw("java/lang/InternalError", "blocking call not supported inside a static initializer"); goto exception; }
                continue;     /* re-execute the invoke when this thread runs again */
            }
            if (vm.exc) goto exception;
            sp = sp - m->nargs + m->retsize;
            pc += (*pc == 0xb9) ? 5 : 3;
            jzre = (jz_mode == 2);
            continue;
        } else {
            if (!m->code) { SYNC(); vm_throw("java/lang/AbstractMethodError", m->name); goto exception; }
            slot_t *nfp = sp - m->nargs;
            if (nfp + m->max_locals + HDR + m->max_stack + 64 > vm.stack_end) {
                SYNC(); vm_throw("java/lang/StackOverflowError", NULL); goto exception;
            }
            ref_t lock = 0;
            if (m->access & ACC_SYNC) {
                SYNC();
                lock = (m->access & ACC_STATIC) ? class_mirror(m->cls) : (ref_t)sp[-m->nargs];
                if (!lock) { vm_oom(); goto exception; }
                if (!mon_try_enter(lock)) {
                    if (!top) { vm_throw("java/lang/IllegalMonitorStateException", "monitor contention outside the scheduler"); goto exception; }
                    cur_thread->state = TS_MONBLOCK; cur_thread->blocked_on = lock; vm.sw = 1;
                    continue;
                }
            }
            for (slot_t *z = nfp + m->nargs; z < nfp + m->max_locals; z++) *z = 0;
            slot_t *hdr = nfp + m->max_locals;
            hdr[0] = (slot_t)P2R(cur); hdr[1] = (slot_t)P2R(pc); hdr[2] = (slot_t)P2R(fp); hdr[3] = (slot_t)P2R(m); hdr[4] = (slot_t)lock;
            cur = m; fp = nfp; sp = hdr + HDR; pc = m->code; cc = m->cls;
            if (jz_mode == 2) { if (!m->jz) jz_classify(m); jzre = 1; }
            continue;
        }

    do_return: {
            PSAMP();
            slot_t *hdr = fp + cur->max_locals;
            Method *caller = R2P((ref_t)hdr[0]);
            uint8_t *rpc = R2P((ref_t)hdr[1]);
            slot_t *cfp = R2P((ref_t)hdr[2]);
            int rs = cur->retsize;
            slot_t *src = sp - rs;
            if (hdr[4]) mon_exit((ref_t)hdr[4]);
            for (int i = 0; i < rs; i++) fp[i] = src[i];
            sp = fp + rs;
            if (!caller) return 0;
            if ((ref_t)P2R(caller) == THREAD_ENTRY) {
                thread_finish(cur_thread);
                JThread *nt = sched_next();
                if (!nt) return main_thread_failed;
                LOAD_THREAD(nt);
                continue;
            }
            cur = caller; fp = cfp; pc = rpc + ((*rpc == 0xb9) ? 5 : 3); cc = cur->cls;
            jzre = (jz_mode == 2);
            continue;
        }

    exception:
        if (jtr_exc != vm.exc) jtr_n = 0;
        jtr_exc = vm.exc;
        for (;;) {
            Class *ec = CLS(vm.exc);
            unsigned off = (unsigned)(pc - cur->code);
            if (jtr_n < 8) { jtr_m[jtr_n] = cur; jtr_off[jtr_n++] = off; }
            int found = 0;
            for (int k = 0; k < cur->nex; k++) {
                ExEntry *e = &cur->ex[k];
                if (off < e->start || off >= e->end) continue;
                if (e->catch_type == 0) { found = 1; }
                else {
                    ref_t saved = vm.exc; vm.exc = 0;
                    SYNC();
                    root_push(&saved);
                    Class *ct = resolve_class(cc, e->catch_type);
                    root_pop(1);
                    if (!ct) { if (!vm.exc) break; ec = CLS(vm.exc); continue; }     /* resolution failed: new exception is pending */
                    vm.exc = saved;
                    if (class_assignable(ec, ct)) found = 1;
                }
                if (found) {
                    sp = fp + cur->max_locals + HDR;
                    *sp++ = (slot_t)vm.exc; vm.exc = 0;
                    pc = cur->code + e->handler;
                    break;
                }
            }
            if (found) break;
            slot_t *hdr = fp + cur->max_locals;
            Method *caller = R2P((ref_t)hdr[0]);
            if (hdr[4]) mon_exit((ref_t)hdr[4]);
            if (!caller) return 1;
            if ((ref_t)P2R(caller) == THREAD_ENTRY) {
                thread_uncaught(cur_thread, vm.exc);
                if (cur_thread == &jthreads[0]) main_thread_failed = 1;
                vm.exc = 0;
                thread_finish(cur_thread);
                JThread *nt = sched_next();
                if (!nt) return main_thread_failed;
                LOAD_THREAD(nt);
                break;
            }
            pc = R2P((ref_t)hdr[1]); fp = R2P((ref_t)hdr[2]);
            cur = caller; cc = cur->cls;
        }
    }
}

int vm_call(Method *m, const slot_t *args, int nargs, slot_t *ret) {
    slot_t *base = vm.sp;
    if (base + nargs + m->max_locals + m->max_stack + HDR + 64 > vm.stack_end) { vm_throw("java/lang/StackOverflowError", NULL); return 1; }
    for (int i = 0; i < nargs; i++) base[i] = args[i];
    vm.sp = base + nargs;
    int rc;
    if (m->access & ACC_NATIVE) {
        if (!m->native) { vm_throw("java/lang/UnsatisfiedLinkError", m->name); vm.sp = base; return 1; }
        m->native(base);
        rc = vm.exc ? 1 : 0;
    } else rc = run(m, base, 0);
    vm.sp = base;
    if (!rc && ret) for (int i = 0; i < m->retsize; i++) ret[i] = base[i];
    return rc;
}


int run_top(Method *m, slot_t *base) { return run(m, base, 1); }
