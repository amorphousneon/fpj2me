/* Jazelle hardware assist.  The ARM926EJ-S can run most integer bytecodes itself; everything else
 * (calls, field access, new, float math, long math ...) hands back to the C interpreter. */
#include "vm.h"
#include <string.h>
#include <stdint.h>
#ifdef FP_PHONE
#include "syscode.h"
#endif

#define CLS(o) ((Class *)R2P(OW(o)[0]))
#ifdef JZ_PROF
uint32_t jz_prof_hist[256];
#endif
static unsigned st_runs, st_exc0, st_exc4, st_hwtime;
int jz_mode;                 /* 1 = use the hardware path */
uint8_t jz_hw[256];
uint8_t jz_ok[256];          /* opcodes the hardware path can do itself or handle in its own handlers */
static uint8_t jz_len[256];
typedef struct { slot_t *sp, *fp; uint8_t *pc; Method *cur; } jzs_t;   /* shared with jz_asm.s (offsets 0,4,8,12) */
jzs_t jz_state;
Method **jz_meth; static int jz_nmeth = 1;
uint32_t **jz_stat; static int jz_nstat = 1;          /* opcodes the hardware executes natively (used to decide when it is worth entering) */

typedef struct {
    uint32_t *table; uint32_t *fp, *sp; const uint8_t *pc;
    uint32_t exit, cfg_main, cfg_arr, enable, r[4], has_l0, r4out;
} jzctx;
static jzctx ctx;
static int jz_enabled;

static void hw_set(int a, int b) { for (int i = a; i <= b; i++) jz_hw[i] = 1; }

static void hw_init(void) {
    hw_set(0x00, 0x08); hw_set(0x0b, 0x0e); hw_set(0x10, 0x11);
    hw_set(0x15, 0x15); hw_set(0x17, 0x17); hw_set(0x19, 0x19); hw_set(0x1a, 0x1d); hw_set(0x22, 0x25); hw_set(0x2a, 0x2d);
    hw_set(0x2e, 0x2e); hw_set(0x30, 0x30); hw_set(0x32, 0x35);
    hw_set(0x36, 0x36); hw_set(0x38, 0x38); hw_set(0x3a, 0x3e); hw_set(0x43, 0x46); hw_set(0x4b, 0x4f);
    hw_set(0x51, 0x51); hw_set(0x54, 0x5f);
    hw_set(0x60, 0x60); hw_set(0x64, 0x64); hw_set(0x68, 0x68); hw_set(0x74, 0x74); hw_set(0x76, 0x76);
    hw_set(0x78, 0x78); hw_set(0x7a, 0x7a); hw_set(0x7c, 0x7c); hw_set(0x7e, 0x7e); hw_set(0x80, 0x80); hw_set(0x82, 0x82);
    hw_set(0xe0, 0xe1); hw_set(0x84, 0x84); hw_set(0x91, 0x93); hw_set(0x99, 0xa7); hw_set(0xbe, 0xbe); hw_set(0xc6, 0xc7);
}

/* length of the opcode at p (0 = variable / unsupported, method not eligible) */
static int oplen(const uint8_t *p) {
    unsigned op = *p;
    if (op == 0x10 || op == 0x12 || (op >= 0x15 && op <= 0x19) || (op >= 0x36 && op <= 0x3a) || op == 0xbc || op == 0xa9) return 2;
    if (op == 0x11 || op == 0x13 || op == 0x14 || op == 0x84 || (op >= 0x99 && op <= 0xa8) || (op >= 0xb2 && op <= 0xb8) ||
        (op >= 0xe0 && op <= 0xe5) || op == 0xbb || op == 0xbd || op == 0xc0 || op == 0xc1 || op == 0xc6 || op == 0xc7) return 3;
    if (op == 0xb9 || op == 0xba || op == 0xc8 || op == 0xc9) return 5;
    if (op == 0xc5) return 4;
    if (op == 0xaa || op == 0xab || op == 0xc4) return 0;
    return 1;
}

/* Methods with switches (padding is relative to the code address), jsr/ret or wide stay on the interpreter. */
static int op_excluded(unsigned op) { return op == 0xa8 || op == 0xa9 || op == 0xc9; }

static void jz_table_trap(unsigned op);
static struct { const uint8_t *pc, *from; uint8_t v; } wcache[256];

/* "e0,78-7c" : opcodes (hex) that the hardware must not be used for (a loop containing one stays in software) */
void jz_exclude(const char *p) {
    while (*p) {
        while (*p == ' ' || *p == ',' || *p == ';') p++;
        if (!*p) break;
        char *e; unsigned a = (unsigned)strtoul(p, &e, 16), b = a;
        if (e == p) { p++; continue; }
        p = e;
        if (*p == '-') { p++; b = (unsigned)strtoul(p, &e, 16); p = e; }
        for (; a <= b && a < 256; a++) {
            jz_hw[a] = 0; jz_ok[a] = 0;
            if (a >= 0xe0 || (a >= 0xac && a <= 0xb1)) jz_table_trap(a);
            if (a == 0xb4) { jz_hw[0xe0] = 0; jz_ok[0xe0] = 0; jz_table_trap(0xe0); }
            if (a == 0xb5) { jz_hw[0xe1] = 0; jz_ok[0xe1] = 0; jz_table_trap(0xe1); }
        }
    }
    memset(wcache, 0, sizeof wcache);
}

int jz_classify(Method *m);
static int oplen_op(unsigned op) { uint8_t b[1]; b[0] = (uint8_t)op; return oplen(b); }

static void ok_init(int mode) {
    for (int i = 0; i < 256; i++) { jz_ok[i] = jz_hw[i]; jz_len[i] = (uint8_t)(oplen_op((unsigned)i) ? oplen_op((unsigned)i) : 1); }
    if (mode == 2) {
        for (int i = 0xe2; i <= 0xe5; i++) jz_ok[i] = 1;
        for (int i = 0xac; i <= 0xb1; i++) jz_ok[i] = 1;
    }
}

/* Is the code at pc worth handing to the hardware: the next two opcodes are things it can do or handle. */
int jz_ready_end(const uint8_t *pc, const uint8_t *end) {
    for (int k = 0; k < 3; k++) {
        if (end && pc >= end) return 0;
        unsigned o = *pc;
        if (!jz_ok[o]) return 0;
        if (o >= 0xac && o <= 0xb1) return 1;
        pc += jz_len[o];
    }
    return 1;
}
int jz_ready(const uint8_t *pc) { return jz_ready_end(pc, NULL); }

/* head = loop start (branch target), from = address of the backward branch.  A hand-over costs about as much as
 * 4-5 interpreted bytecodes, so a loop is only entered if its whole body can stay in the hardware path. */
int jz_loop(Method *m, const uint8_t *head, const uint8_t *from) {
    unsigned h = (unsigned)(((uintptr_t)head >> 1) ^ ((uintptr_t)from >> 3)) & 255;
    if (wcache[h].pc == head && wcache[h].from == from) return wcache[h].v;
    int v = 1, work = 0;
    if (from < head || from - head > 400) v = 0;
    for (const uint8_t *p = head; v && p <= from; p += jz_len[*p]) {
        unsigned o = *p;
        if (!jz_ok[o]) v = 0;
        if ((o >= 0x36 && o <= 0x56) || o == 0x84 || o == 0xe1 || o == 0xe3 || o == 0xe4 || o == 0xe5) work = 1;
    }
    /* a loop that stores nothing and calls nothing is a wait-for-another-thread spin: the hardware cannot be preempted */
    if (!work) v = 0;
    if (v) { if (m->jz == 0) jz_classify(m); if (m->jz != 1 && m->jz != 3) v = 0; }
    wcache[h].pc = head; wcache[h].from = from; wcache[h].v = (uint8_t)v;
    return v;
}

static void cache_code(const uint8_t *code, uint32_t len);

/* Does executing this opcode count as "doing something" a loop can be preempted at or finish through?  Pure loads and
 * arithmetic on locals do not: a loop made only of those is a spin-wait the hardware could never be pulled out of. */
static int jz_pure(unsigned o) {
    if (o == 0xb2 || o == 0xb4 || o == 0xe2) return 1;
    return jz_hw[o] && !(o >= 0x36 && o <= 0x56) && o != 0x84 && o != 0xe1;
}

/* 0 = not yet classified, 1 = whole method may run in hardware, 3 = only loops that pass jz_loop may,
 * 2 = never (native, synchronized, abstract, switches/jsr/wide).  Also makes the bytecode visible to the hardware fetch. */
int jz_classify(Method *m) {
    if (!m->code || !m->code_len || (m->access & (ACC_NATIVE | ACC_SYNC | ACC_ABSTRACT))) { m->jz = 2; return 0; }
    const uint8_t *code = m->code, *end = m->code + m->code_len;
    int hazard = 0;
    for (const uint8_t *p = code; p < end; ) {
        int n = oplen(p);
        if (!n || p + n > end || op_excluded(*p)) { m->jz = 2; return 0; }
        unsigned o = *p;
        if (((o >= 0x99 && o <= 0xa7) || o == 0xc6 || o == 0xc7) && (int16_t)(p[1] << 8 | p[2]) < 0) {
            const uint8_t *h = p + (int16_t)(p[1] << 8 | p[2]);
            if (h < code) { m->jz = 2; return 0; }
            int work = 0;
            for (const uint8_t *q = h; q <= p; q += oplen(q) ? oplen(q) : 1) if (!jz_pure(*q)) { work = 1; break; }
            if (!work) hazard = 1;
        }
        p += n;
    }
    m->jz = hazard ? 3 : 1;
    cache_code(m->code, m->code_len);
    return 1;
}

/* ---------- handlers called from the hardware path (via shims in jz_asm.s); 0 = done, 1 = let the interpreter do it ---------- */
extern jzs_t jz_state;
#define J jz_state

int jzh_invoke(int virt) {
    uint8_t *pc = J.pc;
    unsigned idx = (unsigned)(pc[1] | (pc[2] << 8));
    if (!jz_meth || idx >= 8192u) return 1;
    Method *m = jz_meth[idx];
    if (!m) return 1;
    slot_t *sp = J.sp;
    if (!(m->access & ACC_STATIC)) {
        ref_t r = (ref_t)sp[-m->nargs];
        if (!r) return 1;
        if (virt) {
            if (m->vindex < 0 || m->vindex >= CLS(r)->nvtable) return 1;
            m = CLS(r)->vtable[m->vindex];
            if (!m) return 1;
        }
    }
    if (m->jz == 0) jz_classify(m);
    if (m->jz != 1 || !jz_ready_end(m->code, m->code + m->code_len) || vm.slice <= 1) return 1;
    slot_t *nfp = sp - m->nargs;
    if (nfp + m->max_locals + HDR + m->max_stack + 64 > vm.stack_end) return 1;
    vm.slice--;
    for (slot_t *z = nfp + m->nargs; z < nfp + m->max_locals; z++) *z = 0;
    slot_t *hdr = nfp + m->max_locals;
    hdr[0] = (slot_t)P2R(J.cur); hdr[1] = (slot_t)P2R(pc); hdr[2] = (slot_t)P2R(J.fp); hdr[3] = (slot_t)P2R(m); hdr[4] = 0;
    J.cur = m; J.fp = nfp; J.sp = hdr + HDR; J.pc = m->code;
    return 0;
}

int jzh_return(int unused) {
    (void)unused;
    Method *cur = J.cur; slot_t *fp = J.fp;
    slot_t *hdr = fp + cur->max_locals;
    Method *caller = R2P((ref_t)hdr[0]);
    if ((uintptr_t)caller <= 1 || hdr[4] || caller->jz != 1 || vm.slice <= 1 || vm.sw) return 1;
    uint8_t *rpc = R2P((ref_t)hdr[1]);
    uint8_t *npc = rpc + ((*rpc == 0xb9) ? 5 : 3);
    if (!jz_ready_end(npc, caller->code + caller->code_len)) return 1;
    slot_t *cfp = R2P((ref_t)hdr[2]);
    int rs = cur->retsize;
    slot_t *src = J.sp - rs;
    for (int i = 0; i < rs; i++) fp[i] = src[i];
    J.sp = fp + rs; J.cur = caller; J.fp = cfp; J.pc = npc;
    return 0;
}

static void patch(uint8_t *pc, unsigned op, unsigned idx);
int jz_quick_static(uint8_t *pc, Field *f, int put) {
    if (!jz_stat || jz_mode != 2 || f->size != 1 || f->cls->state != ST_INITED) return 0;
    unsigned op = put ? 0xe3 : 0xe2;
    if (!jz_ok[op]) return 0;
    if (!f->qidx) {
        if (jz_nstat >= 8192) return 0;
        jz_stat[jz_nstat] = (uint32_t *)(f->cls->statics + f->slot);
        f->qidx = (uint16_t)jz_nstat++;
    }
    patch(pc, op, f->qidx);
    return 1;
}
int jz_quick_invoke(uint8_t *pc, Method *m, int virt) {
    if (!jz_meth || jz_mode != 2 || !jz_ok[virt ? 0xe5 : 0xe4] || (m->access & ACC_NATIVE) || 1) return 0;
    if (!m->qidx) {
        if (jz_nmeth >= 8192) return 0;
        jz_meth[jz_nmeth] = m;
        m->qidx = (uint16_t)jz_nmeth++;
    }
    patch(pc, virt ? 0xe5 : 0xe4, m->qidx);
    return 1;
}

static int jz_alloc_tables(void) {
    if (!jz_meth) {
        if (!plat_can_alloc(8192u * sizeof(*jz_meth) + 512u)) return 0;
        jz_meth = calloc(8192, sizeof(*jz_meth));
        if (!jz_meth) return 0;
    }
    if (!jz_stat) {
        if (!plat_can_alloc(8192u * sizeof(*jz_stat) + 512u)) {
            free(jz_meth); jz_meth = NULL;
            return 0;
        }
        jz_stat = calloc(8192, sizeof(*jz_stat));
        if (!jz_stat) {
            free(jz_meth); jz_meth = NULL;
            return 0;
        }
    }
    return 1;
}

static void jz_free_tables(void) {
    free(jz_meth); jz_meth = NULL;
    free(jz_stat); jz_stat = NULL;
}

#ifdef JZ_SIM
/* ---------- software stand-in for the hardware, used on the PC to test the glue ---------- */
static void jz_run(jzctx *c) {
    int32_t *fp = (int32_t *)c->fp, *sp = (int32_t *)c->sp; const uint8_t *pc = c->pc;
#define NULLCHK(a) if (!(a)) { c->exit = 0; goto done; }
#define BOUNDS(a, i) if ((uint32_t)(i) >= OW(a)[1]) { c->exit = 4; goto done; }
    for (;;) {
        unsigned op = *pc;
        switch (op) {
        case 0x00: pc++; break;
        case 0x01: *sp++ = 0; pc++; break;
        case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07: case 0x08: *sp++ = (int)op - 3; pc++; break;
        case 0x0b: *sp++ = 0; pc++; break;
        case 0x0c: *sp++ = 0x3f800000; pc++; break;
        case 0x0d: *sp++ = 0x40000000; pc++; break;
        case 0x0e: *sp++ = 0; *sp++ = 0; pc++; break;
        case 0x10: *sp++ = (int8_t)pc[1]; pc += 2; break;
        case 0x11: *sp++ = (int16_t)(pc[1] << 8 | pc[2]); pc += 3; break;
        case 0x15: case 0x17: case 0x19: *sp++ = fp[pc[1]]; pc += 2; break;
        case 0x1a: case 0x1b: case 0x1c: case 0x1d: *sp++ = fp[op - 0x1a]; pc++; break;
        case 0x22: case 0x23: case 0x24: case 0x25: *sp++ = fp[op - 0x22]; pc++; break;
        case 0x2a: case 0x2b: case 0x2c: case 0x2d: *sp++ = fp[op - 0x2a]; pc++; break;
        case 0x2e: case 0x30: case 0x32: case 0x33: case 0x34: case 0x35: {
            uint32_t a = (uint32_t)sp[-2]; int32_t i = sp[-1];
            NULLCHK(a); BOUNDS(a, i);
            int32_t v;
            switch (op) { case 0x33: v = ((int8_t *)(OW(a) + 2))[i]; break; case 0x34: v = ((uint16_t *)(OW(a) + 2))[i]; break;
                          case 0x35: v = ((int16_t *)(OW(a) + 2))[i]; break; default: v = ((int32_t *)(OW(a) + 2))[i]; }
            sp -= 2; *sp++ = v; pc++; break; }
        case 0x36: case 0x38: case 0x3a: fp[pc[1]] = *--sp; pc += 2; break;
        case 0x3b: case 0x3c: case 0x3d: case 0x3e: fp[op - 0x3b] = *--sp; pc++; break;
        case 0x43: case 0x44: case 0x45: case 0x46: fp[op - 0x43] = *--sp; pc++; break;
        case 0x4b: case 0x4c: case 0x4d: case 0x4e: fp[op - 0x4b] = *--sp; pc++; break;
        case 0x4f: case 0x51: case 0x54: case 0x55: case 0x56: {
            uint32_t a = (uint32_t)sp[-3]; int32_t i = sp[-2], v = sp[-1];
            NULLCHK(a); BOUNDS(a, i);
            if (op == 0x54) ((int8_t *)(OW(a) + 2))[i] = (int8_t)v;
            else if (op == 0x55 || op == 0x56) ((int16_t *)(OW(a) + 2))[i] = (int16_t)v;
            else ((int32_t *)(OW(a) + 2))[i] = v;
            sp -= 3; pc++; break; }
        case 0x57: sp--; pc++; break;
        case 0x58: sp -= 2; pc++; break;
        case 0x59: sp[0] = sp[-1]; sp++; pc++; break;
        case 0x5a: { int32_t v1 = sp[-1], v2 = sp[-2]; sp[-2] = v1; sp[-1] = v2; sp[0] = v1; sp++; pc++; break; }
        case 0x5b: { int32_t v1 = sp[-1], v2 = sp[-2], v3 = sp[-3]; sp[-3] = v1; sp[-2] = v3; sp[-1] = v2; sp[0] = v1; sp++; pc++; break; }
        case 0x5c: sp[0] = sp[-2]; sp[1] = sp[-1]; sp += 2; pc++; break;
        case 0x5d: { int32_t v1 = sp[-1], v2 = sp[-2], v3 = sp[-3]; sp[-3] = v2; sp[-2] = v1; sp[-1] = v3; sp[0] = v2; sp[1] = v1; sp += 2; pc++; break; }
        case 0x5e: { int32_t v1 = sp[-1], v2 = sp[-2], v3 = sp[-3], v4 = sp[-4];
            sp[-4] = v2; sp[-3] = v1; sp[-2] = v4; sp[-1] = v3; sp[0] = v2; sp[1] = v1; sp += 2; pc++; break; }
        case 0x5f: { int32_t t = sp[-1]; sp[-1] = sp[-2]; sp[-2] = t; pc++; break; }
        case 0x60: sp[-2] = (int32_t)((uint32_t)sp[-2] + (uint32_t)sp[-1]); sp--; pc++; break;
        case 0x64: sp[-2] = (int32_t)((uint32_t)sp[-2] - (uint32_t)sp[-1]); sp--; pc++; break;
        case 0x68: sp[-2] = (int32_t)((uint32_t)sp[-2] * (uint32_t)sp[-1]); sp--; pc++; break;
        case 0x74: sp[-1] = (int32_t)(0u - (uint32_t)sp[-1]); pc++; break;
        case 0x76: sp[-1] = (int32_t)((uint32_t)sp[-1] ^ 0x80000000u); pc++; break;
        case 0x78: sp[-2] = (int32_t)((uint32_t)sp[-2] << (sp[-1] & 31)); sp--; pc++; break;
        case 0x7a: sp[-2] = sp[-2] >> (sp[-1] & 31); sp--; pc++; break;
        case 0x7c: sp[-2] = (int32_t)((uint32_t)sp[-2] >> (sp[-1] & 31)); sp--; pc++; break;
        case 0x7e: sp[-2] &= sp[-1]; sp--; pc++; break;
        case 0x80: sp[-2] |= sp[-1]; sp--; pc++; break;
        case 0x82: sp[-2] ^= sp[-1]; sp--; pc++; break;
        case 0x84: fp[pc[1]] = (int32_t)((uint32_t)fp[pc[1]] + (uint32_t)(int32_t)(int8_t)pc[2]); pc += 3; break;
        case 0x91: sp[-1] = (int8_t)sp[-1]; pc++; break;
        case 0x92: sp[-1] = (uint16_t)sp[-1]; pc++; break;
        case 0x93: sp[-1] = (int16_t)sp[-1]; pc++; break;
        case 0x99: case 0x9a: case 0x9b: case 0x9c: case 0x9d: case 0x9e: case 0xc6: case 0xc7: {
            int32_t v = *--sp; int t;
            switch (op) { case 0x99: case 0xc6: t = v == 0; break; case 0x9a: case 0xc7: t = v != 0; break; case 0x9b: t = v < 0; break;
                          case 0x9c: t = v >= 0; break; case 0x9d: t = v > 0; break; default: t = v <= 0; }
            pc += t ? (int16_t)(pc[1] << 8 | pc[2]) : 3; break; }
        case 0x9f: case 0xa0: case 0xa1: case 0xa2: case 0xa3: case 0xa4: case 0xa5: case 0xa6: {
            int32_t b = sp[-1], a = sp[-2]; int t; sp -= 2;
            switch (op) { case 0x9f: case 0xa5: t = a == b; break; case 0xa0: case 0xa6: t = a != b; break; case 0xa1: t = a < b; break;
                          case 0xa2: t = a >= b; break; case 0xa3: t = a > b; break; default: t = a <= b; }
            pc += t ? (int16_t)(pc[1] << 8 | pc[2]) : 3; break; }
        case 0xa7: pc += (int16_t)(pc[1] << 8 | pc[2]); break;
        case 0xbe: { uint32_t a = (uint32_t)sp[-1]; NULLCHK(a); sp[-1] = (int32_t)OW(a)[1]; pc++; break; }
        case 0xe0: if (!jz_ok[op]) { c->exit = 0x100 | op; goto done; }
            { uint32_t a = (uint32_t)sp[-1]; NULLCHK(a); sp[-1] = (int32_t)OW(a)[pc[1] | pc[2] << 8]; pc += 3; break; }
        case 0xe1: if (!jz_ok[op]) { c->exit = 0x100 | op; goto done; }
            { uint32_t a = (uint32_t)sp[-2]; NULLCHK(a); OW(a)[pc[1] | pc[2] << 8] = (uint32_t)sp[-1]; sp -= 2; pc += 3; break; }
        case 0xe2: case 0xe3:
            if (!jz_ok[op]) { c->exit = 0x100 | op; goto done; }
            { int32_t *q = (int32_t *)jz_stat[pc[1] | pc[2] << 8];
              if (op == 0xe2) *sp++ = *q; else *q = *--sp; pc += 3; break; }
        case 0xe4: case 0xe5: case 0xac: case 0xad: case 0xae: case 0xaf: case 0xb0: case 0xb1: {
            if (!jz_ok[op]) { c->exit = 0x100 | op; goto done; }
            J.sp = (slot_t *)sp; J.fp = (slot_t *)fp; J.pc = (uint8_t *)pc;
            if (op >= 0xe4 ? jzh_invoke((int)op - 0xe4) : jzh_return(0)) { c->exit = 0x100 | op; goto done; }
            sp = (int32_t *)J.sp; fp = (int32_t *)J.fp; pc = J.pc; break; }
        default: c->exit = 0x100 | op; goto done;
        }
    }
done:
    c->fp = (uint32_t *)fp;
    c->sp = (uint32_t *)sp; c->pc = pc;
}
static void cache_code(const uint8_t *code, uint32_t len) { (void)code; (void)len; }
void jz_quicken(uint8_t *pc, uint32_t slot, int put) { memset(wcache, 0, sizeof wcache); pc[0] = put ? 0xe1 : 0xe0; pc[1] = (uint8_t)slot; pc[2] = (uint8_t)(slot >> 8); }
static void patch(uint8_t *pc, unsigned op, unsigned idx) { memset(wcache, 0, sizeof wcache); pc[1] = (uint8_t)idx; pc[2] = (uint8_t)(idx >> 8); pc[0] = (uint8_t)op; }
static void jz_table_trap(unsigned op) { (void)op; }
#include <stdio.h>
static unsigned n_exec, n_exc;
static void jz_stats(void) { fprintf(stderr, "jz: %u hardware runs, %u exceptions\n", n_exec, n_exc); }
int jz_init(int mode) { if (!jz_alloc_tables()) return 0; hw_init(); ok_init(mode); jz_mode = mode; atexit(jz_stats); return 1; }
#define JZ_COUNT(x) (x)
void jz_shutdown(void) {
    jz_enabled = 0;
    jz_mode = 0;
    jz_nmeth = 1;
    jz_nstat = 1;
    ctx.table = NULL;
    memset(&jz_state, 0, sizeof jz_state);
    jz_free_tables();
    memset(wcache, 0, sizeof wcache);
    memset(jz_hw, 0, sizeof jz_hw);
    memset(jz_ok, 0, sizeof jz_ok);
    memset(jz_len, 0, sizeof jz_len);
    st_runs = st_exc0 = st_exc4 = st_hwtime = 0;
}
#else
extern void jz_run(jzctx *c);
extern uint32_t jz_id(void);
extern void jz_off(void);
extern void jz_trap(void), jz_ex0(void), jz_ex1(void), jz_ex2(void), jz_ex3(void), jz_ex4(void), jz_ex5(void), jz_ex6(void), jz_ex7(void);
extern void jz_qgf(void), jz_qpf(void), jz_sync(const void *, uint32_t);
static uint32_t table_mem[272 + 256];

#define MAINCFG (1u | 1u << 29)
#define ARRCFG (2u << 8 | 1u << 12)

static void cache_code(const uint8_t *code, uint32_t len) { jz_sync(code, len); }

void jz_quicken(uint8_t *pc, uint32_t slot, int put) {
    memset(wcache, 0, sizeof wcache);
    pc[1] = (uint8_t)slot; pc[2] = (uint8_t)(slot >> 8); pc[0] = put ? 0xe1 : 0xe0;
    jz_sync(pc, 3);
}

extern void jz_qgs(void), jz_qps(void), jz_h_inv0(void), jz_h_inv1(void), jz_h_ret(void);
static void patch(uint8_t *pc, unsigned op, unsigned idx) {
    memset(wcache, 0, sizeof wcache);
    pc[1] = (uint8_t)idx; pc[2] = (uint8_t)(idx >> 8); pc[0] = (uint8_t)op;
    jz_sync(pc, 3);
}
static void jz_table_trap(unsigned op) { if (ctx.table) ctx.table[op] = (uint32_t)(uintptr_t)jz_trap; }

int jz_init(int mode) {
    if (jz_id() == 0) return 0;
    if (!jz_alloc_tables()) return 0;
    hw_init(); ok_init(mode);
    uint32_t *t = (uint32_t *)(((uintptr_t)table_mem + 1023) & ~1023u);
    for (int i = 0; i < 256; i++) t[i] = (uint32_t)(uintptr_t)jz_trap;
    t[0xe0] = (uint32_t)(uintptr_t)jz_qgf; t[0xe1] = (uint32_t)(uintptr_t)jz_qpf;
    if (mode == 2) {
        t[0xe2] = (uint32_t)(uintptr_t)jz_qgs; t[0xe3] = (uint32_t)(uintptr_t)jz_qps;
        t[0xe4] = (uint32_t)(uintptr_t)jz_h_inv0; t[0xe5] = (uint32_t)(uintptr_t)jz_h_inv1;
        for (int i = 0xac; i <= 0xb1; i++) t[i] = (uint32_t)(uintptr_t)jz_h_ret;
    }
    t[0x100] = (uint32_t)(uintptr_t)jz_ex0; t[0x101] = (uint32_t)(uintptr_t)jz_ex1;
    t[0x102] = (uint32_t)(uintptr_t)jz_ex2; t[0x103] = (uint32_t)(uintptr_t)jz_ex3;
    t[0x104] = (uint32_t)(uintptr_t)jz_ex4; t[0x105] = (uint32_t)(uintptr_t)jz_ex5;
    t[0x106] = (uint32_t)(uintptr_t)jz_ex6; t[0x107] = (uint32_t)(uintptr_t)jz_ex7;
    ctx.table = t; ctx.cfg_main = MAINCFG; ctx.cfg_arr = ARRCFG;
    clean_dcache();
    jz_mode = mode;
    return 1;
}
void jz_shutdown(void) {
    if (jz_enabled) { jz_off(); jz_enabled = 0; }
    jz_mode = 0;
    jz_nmeth = 1;
    jz_nstat = 1;
    ctx.table = NULL;
    memset(&jz_state, 0, sizeof jz_state);
    jz_free_tables();
    memset(wcache, 0, sizeof wcache);
    memset(jz_hw, 0, sizeof jz_hw);
    memset(jz_ok, 0, sizeof jz_ok);
    memset(jz_len, 0, sizeof jz_len);
    st_runs = st_exc0 = st_exc4 = st_hwtime = 0;
}
#endif

/* Run bytecodes in hardware from *pc, in method *cur.  Calls and returns handled in hardware change *cur and *fp.
 * Returns the exit code: >= 0x100 = hardware hit opcode (code & 0xff) it cannot run (state is consistent, *pc is that
 * opcode), 0 = null pointer, 4 = array index out of range. */
int jz_exec(Method **cur, slot_t **fp, slot_t **sp, uint8_t **pc) {
    st_runs++;
    jz_state.cur = *cur;
    ctx.fp = (uint32_t *)*fp; ctx.sp = (uint32_t *)*sp; ctx.pc = *pc; ctx.has_l0 = 0;
    ctx.enable = !jz_enabled; jz_enabled = 1;
    jz_run(&ctx);
#ifdef JZ_SIM
    n_exec++; if (ctx.exit < 0x100) n_exc++;
#endif
    *cur = jz_state.cur; *fp = (slot_t *)ctx.fp;
    *sp = (slot_t *)ctx.sp; *pc = (uint8_t *)ctx.pc;
    if (ctx.exit == 0) st_exc0++; else if (ctx.exit == 4) st_exc4++;
    return (int)ctx.exit;
}

/* printed at exit (USB console): how the hardware path was used, and (JZ_PROF builds) which opcodes the interpreter ran */
void m3g_report(void);
void jz_report(void) {
    m3g_report();
#ifdef JZ_PROF
    { extern struct mt_ent { Method *m; unsigned calls, sw, hw, ms; } mt_tab[2048]; static const char *lab[4] = { "calls", "sw-bytecodes", "hw-runs", "sampled ms (excl. natives)" };
      for (int w = 3; w >= 0; w--) { printf("[methprof] top by %s:\n", lab[w]);
        for (int r = 0; r < 14; r++) { int b = -1; unsigned bv = 0; for (int k = 0; k < 2048; k++) { Method *mm = mt_tab[k].m; if (!mm) continue; unsigned v = w == 0 ? mt_tab[k].calls : w == 1 ? mt_tab[k].sw : w == 2 ? mt_tab[k].hw : mt_tab[k].ms; if (v > bv) { bv = v; b = k; } }
          if (b < 0) break; { Method *mm = mt_tab[b].m; printf("[methprof] %9u  calls %8u sw %9u hw %8u ms %7u  %s.%s%s\n", bv, mt_tab[b].calls, mt_tab[b].sw, mt_tab[b].hw, mt_tab[b].ms, mm->cls ? mm->cls->name : "?", mm->name, mm->desc); }
          if (w == 0) mt_tab[b].calls = 0; else if (w == 1) mt_tab[b].sw = 0; else if (w == 2) mt_tab[b].hw = 0; else mt_tab[b].ms = 0; } } }
    { extern struct pn_ent { Method *m; unsigned ms, n; } pn_tab[512];
      for (int r = 0; r < 18; r++) { int b = -1; for (int k = 0; k < 512; k++) if (pn_tab[k].m && (b < 0 || pn_tab[k].ms > pn_tab[b].ms)) b = k;
        if (b < 0) break; printf("[natprof] %7u ms %8u calls  %s.%s%s\n", pn_tab[b].ms, pn_tab[b].n, pn_tab[b].m->cls ? pn_tab[b].m->cls->name : "?", pn_tab[b].m->name, pn_tab[b].m->desc); pn_tab[b].ms = 0; pn_tab[b].m = (Method*)0 + 0; pn_tab[b].n = 0; } }
    { extern size_t mem_meta_used(void), mem_meta_total(void); printf("[meta] metadata used %u of %u KB\n", (unsigned)(mem_meta_used() >> 10), (unsigned)(mem_meta_total() >> 10)); }
    { extern unsigned m3d_st_tri, m3d_st_tex, m3d_st_bbox, m3d_st_in, m3d_st_wr, m3d_st_rej; { extern unsigned m3d_bk[8][6]; for (int k = 0; k < 7; k++) printf("[m3dbk] class %d: %u calls, %u ms, %u tris, bbox %u, inside %u, drawn %u\n", k, m3d_bk[k][0], m3d_bk[k][1], m3d_bk[k][2], m3d_bk[k][3], m3d_bk[k][4], m3d_bk[k][5]); }
      printf("[m3d] %u calls rejected early; %u tris (%u textured), bbox pixels %u, inside %u, drawn %u\n", m3d_st_rej, m3d_st_tri, m3d_st_tex, m3d_st_bbox, m3d_st_in, m3d_st_wr); }
#endif
    printf("[jazelle] %u hardware runs, %u null exits, %u array-bounds exits\n", st_runs, st_exc0, st_exc4);
#define CLS(o) ((Class *)R2P(OW(o)[0]))
#ifdef JZ_PROF
    uint64_t tot = 0; int used[256] = {0};
    for (int k = 0; k < 256; k++) tot += jz_prof_hist[k];
    printf("[prof] %u interpreted bytecodes; top opcodes:\n", (unsigned)tot);
    for (int n = 0; n < 24; n++) {
        int best = -1;
        for (int k = 0; k < 256; k++) if (!used[k] && (best < 0 || jz_prof_hist[k] > jz_prof_hist[best])) best = k;
        if (best < 0 || !jz_prof_hist[best]) break;
        used[best] = 1;
        printf("[prof] %02x %s %u (%u%%)\n", best, jz_hw[best] ? "hw " : "sw ", jz_prof_hist[best], (unsigned)(jz_prof_hist[best] * 100ull / tot));
    }
#endif
}
