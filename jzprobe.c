/* Jazelle probe: measures how the ARM926EJ-S Jazelle hardware behaves, so the VM can use it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "syscode.h"

typedef struct {
	uint32_t *table; uint32_t *fp, *sp; const uint8_t *pc;
	uint32_t exit, cfg_main, cfg_arr, enable, r[4], has_l0, r4out;
} jzctx;
extern void jz_run(jzctx *c);
extern uint32_t jz_id(void);
extern void jz_off(void);
extern void jz_trap(void), jz_ex0(void), jz_ex1(void), jz_ex2(void), jz_ex3(void),
	jz_ex4(void), jz_ex5(void), jz_ex6(void), jz_ex7(void);

extern void plat_write(int fd, const char *buf, int n);
static FILE *rep;
static int rep_lines;
static void say(int console, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void say(int console, const char *fmt, ...) {
	char b[200]; va_list ap;
	va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
	if (rep) { fputs(b, rep); fflush(rep); }
	if (console) plat_write(1, b, (int)strlen(b));
	rep_lines++;
}

#define MAINCFG (1u | 1u << 29)
#define ARRCFG (2u << 8 | 1u << 12)

extern void jz_qgf(void), jz_qpf(void);
static uint32_t table_mem[272 + 256];
static uint32_t *table;

static void table_init(void) {
	int i;
	table = (uint32_t*)(((uintptr_t)table_mem + 1023) & ~1023u);
	for (i = 0; i < 256; i++) table[i] = (uint32_t)(uintptr_t)jz_trap;
	table[0xe0] = (uint32_t)(uintptr_t)jz_qgf; table[0xe1] = (uint32_t)(uintptr_t)jz_qpf;
	table[0x100] = (uint32_t)(uintptr_t)jz_ex0; table[0x101] = (uint32_t)(uintptr_t)jz_ex1;
	table[0x102] = (uint32_t)(uintptr_t)jz_ex2; table[0x103] = (uint32_t)(uintptr_t)jz_ex3;
	table[0x104] = (uint32_t)(uintptr_t)jz_ex4; table[0x105] = (uint32_t)(uintptr_t)jz_ex5;
	table[0x106] = (uint32_t)(uintptr_t)jz_ex6; table[0x107] = (uint32_t)(uintptr_t)jz_ex7;
}

static uint8_t code[64];
static uint32_t stk[128], loc[16];
static uint32_t arr[32];   /* int array: [class][length][elements...] */
static uint8_t barr[64];   /* byte array object */

static void sync_caches(void) { clean_invalidate_dcache(); invalidate_icache(); }

static void run1(jzctx *c) {
	c->table = table; c->cfg_main = MAINCFG; c->cfg_arr = ARRCFG; c->enable = 1;
	sync_caches();
	jz_run(c);
}

/* ---- 1. survey of all opcodes ---- */
static int survey(void) {
	int op, hw = 0, sw = 0, exc = 0, other = 0, i;
	uint32_t P = (uint32_t)(uintptr_t)arr;
	say(0, "== survey: op exit lr+ r6+(words) r0..r3  (exit 1ac = ran in hardware then hit ireturn)\n");
	for (op = 0; op < 256; op++) {
		jzctx c; int skip = 0;
		switch (op) { case 0xa8: case 0xa9: case 0xaa: case 0xab: case 0xc4: case 0xc8: case 0xc9: case 0xac: case 0xad: case 0xae: case 0xaf: case 0xb0: case 0xb1: skip = 1; }
		if (op >= 0xfc) skip = 1;
		if (skip) { say(0, "%02x skipped\n", op); continue; }
		memset(code, 0xac, sizeof code);
		code[0] = op; code[1] = 4; code[2] = 0;
		for (i = 0; i < 32; i++) stk[i] = P;
		for (i = 0; i < 16; i++) loc[i] = P;
		memset(&c, 0, sizeof c);
		c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = 1;
		run1(&c);
		say(0, "%02x exit=%03x lr+%d r6%+d  %08x %08x %08x %08x\n", op, c.exit,
			(int)(c.pc - code), (int)(c.sp - (stk + 16)), c.r[0], c.r[1], c.r[2], c.r[3]);
		if (c.exit == 0x1ac) hw++;
		else if ((c.exit & 0x100) && c.pc == code) sw++;
		else if (c.exit < 0x100) exc++;
		else other++;
	}
	say(1, "survey: hardware=%d software=%d exception-exit=%d other=%d\n", hw, sw, exc, other);
	return hw;
}

/* ---- 2. entering with a non-empty memory stack ---- */
static void stackentry(void) {
	int v, i;
	say(1, "== stack-entry: iadd with 5,7 already on the memory stack (want mem top 12)\n");
	for (v = 0; v < 3; v++) {
		jzctx c; static const uint8_t prog[] = { 0x60, 0xac, 0xac, 0xac };
		memset(&c, 0, sizeof c);
		for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
		stk[14] = 5; stk[15] = 7;
		memcpy(code, prog, 4);
		c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = 1; loc[0] = 0;
		if (v == 1) { c.r[0] = 7; c.r[1] = 5; }
		if (v == 2) { c.r[3] = 7; c.r[2] = 5; }
		if (v == 0) { c.r[0] = c.r[1] = c.r[2] = c.r[3] = 0x11111111; }
		run1(&c);
		say(1, "stackentry v%d: exit=%03x r6%+d mem[13..15]=%x %x %x r0..r3=%x %x %x %x\n", v, c.exit,
			(int)(c.sp - (stk + 16)), stk[13], stk[14], stk[15], c.r[0], c.r[1], c.r[2], c.r[3]);
	}
}

/* ---- 3. exceptions ---- */
static void excs(void) {
	static const struct { const char *name; uint8_t b[10]; int n; } t[] = {
		{ "iaload OOB", { 0x2a, 0x10, 100, 0x2e, 0xac }, 5 },
		{ "iaload null", { 0x01, 0x03, 0x2e, 0xac }, 4 },
		{ "idiv by 0", { 0x04, 0x03, 0x6c, 0xac }, 4 },
		{ "irem by 0", { 0x04, 0x03, 0x70, 0xac }, 4 },
		{ "iastore OOB", { 0x2a, 0x10, 100, 0x04, 0x4f, 0xac }, 6 },
		{ "arraylength null", { 0x01, 0xbe, 0xac }, 3 },
		{ "arraylength ok", { 0x2a, 0xbe, 0xac }, 3 },
	};
	unsigned k; int i;
	say(1, "== exceptions\n");
	for (k = 0; k < sizeof t / sizeof t[0]; k++) {
		jzctx c;
		memset(&c, 0, sizeof c);
		for (i = 0; i < 8; i++) arr[2 + i] = 1000 + i;
		arr[1] = 8;
		memset(code, 0xac, sizeof code); memcpy(code, t[k].b, t[k].n);
		for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
		loc[0] = (uint32_t)(uintptr_t)arr;
		c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = 1;
		run1(&c);
		say(1, "%s: exit=%03x lr+%d r6%+d mem[16..18]=%x %x %x r0..r3=%x %x %x %x\n", t[k].name, c.exit,
			(int)(c.pc - code), (int)(c.sp - (stk + 16)), stk[16], stk[17], stk[18],
			c.r[0], c.r[1], c.r[2], c.r[3]);
	}
}

/* ---- 4. array element access ---- */
static void arrays(void) {
	static const struct { const char *name; uint8_t b[8]; int n; } t[] = {
		{ "iaload[2]", { 0x2a, 0x05, 0x2e, 0xac }, 4 },
		{ "baload[1]", { 0x2b, 0x04, 0x33, 0xac }, 4 },
		{ "baload[2] (neg)", { 0x2b, 0x05, 0x33, 0xac }, 4 },
		{ "caload[1]", { 0x2b, 0x04, 0x34, 0xac }, 4 },
		{ "saload[2] (neg)", { 0x2b, 0x05, 0x35, 0xac }, 4 },
		{ "aaload[2]", { 0x2a, 0x05, 0x32, 0xac }, 4 },
	};
	unsigned k; int i;
	say(1, "== arrays (int: 1000+i; byte array bytes 10,20,-30,40..; short at 2: -2)\n");
	for (k = 0; k < sizeof t / sizeof t[0]; k++) {
		jzctx c;
		memset(&c, 0, sizeof c);
		for (i = 0; i < 8; i++) arr[2 + i] = 1000 + i;
		arr[1] = 8;
		barr[4] = 8; barr[5] = barr[6] = barr[7] = 0;
		barr[8] = 10; barr[9] = 20; barr[10] = (uint8_t)-30; barr[11] = 40; barr[12] = 0xfe; barr[13] = 0xff;
		memset(code, 0xac, sizeof code); memcpy(code, t[k].b, t[k].n);
		for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
		loc[0] = (uint32_t)(uintptr_t)arr; loc[1] = (uint32_t)(uintptr_t)barr;
		c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = 1;
		run1(&c);
		say(1, "%s: exit=%03x top=%d (%x)\n", t[k].name, c.exit, (int)stk[16], stk[16]);
	}
}

/* ---- 5. speed ---- */
static const uint8_t bench_code[] = {
	0x03, 0x3c, 0x03, 0x3d, 0xa7, 0x00, 0x10,
	0x1b, 0x1c, 0x06, 0x68, 0x60, 0x1b, 0x05, 0x7a, 0x60, 0x3c,
	0x84, 0x02, 0x01,
	0x1c, 0x1a, 0xa1, 0xff, 0xf1,
	0x1b, 0xac };

static int32_t soft_bench(int32_t n) {
	int32_t l[3], st[8], sp = 0; const uint8_t *pc = bench_code;
	l[0] = n;
	for (;;) {
		switch (*pc) {
		case 0x03: st[sp++] = 0; pc++; break;
		case 0x05: st[sp++] = 2; pc++; break;
		case 0x06: st[sp++] = 3; pc++; break;
		case 0x3c: l[1] = st[--sp]; pc++; break;
		case 0x3d: l[2] = st[--sp]; pc++; break;
		case 0x1a: st[sp++] = l[0]; pc++; break;
		case 0x1b: st[sp++] = l[1]; pc++; break;
		case 0x1c: st[sp++] = l[2]; pc++; break;
		case 0x68: st[sp - 2] *= st[sp - 1]; sp--; pc++; break;
		case 0x60: st[sp - 2] += st[sp - 1]; sp--; pc++; break;
		case 0x7a: st[sp - 2] >>= st[sp - 1] & 31; sp--; pc++; break;
		case 0x84: l[pc[1]] += (int8_t)pc[2]; pc += 3; break;
		case 0xa7: pc += (int16_t)(pc[1] << 8 | pc[2]); break;
		case 0xa1: { int b = st[--sp], a = st[--sp]; if (a < b) pc += (int16_t)(pc[1] << 8 | pc[2]); else pc += 3; break; }
		case 0xac: return st[--sp];
		default: return -1;
		}
	}
}

static void speed(void) {
	int32_t n = 100000, r1; uint32_t t0, t1, t2, t3; jzctx c; int i;
	say(1, "== speed: loop of %d iterations (14 bytecodes each)\n", (int)n);
	t0 = sys_timer_ms(); r1 = soft_bench(n); t1 = sys_timer_ms();
	memset(&c, 0, sizeof c);
	memcpy(code, bench_code, sizeof bench_code);
	for (i = 0; i < 32; i++) stk[i] = 0;
	loc[0] = n; loc[1] = 0; loc[2] = 0;
	c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = 1;
	t2 = sys_timer_ms(); run1(&c); t3 = sys_timer_ms();
	say(1, "soft: %u ms result %d | jazelle: %u ms exit=%03x result %d %s\n", (unsigned)(t1 - t0), (int)r1,
		(unsigned)(t3 - t2), c.exit, (int)stk[16], (int)stk[16] == r1 ? "(same)" : "(DIFFERENT!)");
	say(1, "=> %u k bytecodes/s soft, %u k bytecodes/s jazelle\n",
		(unsigned)((uint32_t)n * 14 / (t1 - t0 ? t1 - t0 : 1)), (unsigned)((uint32_t)n * 14 / (t3 - t2 ? t3 - t2 : 1)));
}

/* handing over to software and back: 3000 checkcast traps in a row */
static void trapcost(void) {
	int N = 3000, i, traps = 0; jzctx c; uint32_t t0, t1;
	int plat_can_alloc(size_t n);
	uint8_t *cb = plat_can_alloc((size_t)(3 * N + 8 + 256)) ? (uint8_t*)malloc(3 * N + 8) : NULL;
	say(1, "== trap round-trip cost\n");
	if (!cb) return;
	for (i = 0; i < N; i++) { cb[3 * i] = 0xc0; cb[3 * i + 1] = 0; cb[3 * i + 2] = 0; }
	cb[3 * N] = 0xac;
	for (i = 0; i < 32; i++) stk[i] = 0;
	memset(&c, 0, sizeof c);
	loc[0] = (uint32_t)(uintptr_t)arr; stk[16] = loc[0];
	c.fp = loc; c.sp = stk + 17; c.pc = cb; c.has_l0 = 1;
	t0 = sys_timer_ms();
	for (;;) {
		run1(&c);
		if (c.exit == 0x1c0) { c.pc += 3; traps++; continue; }
		break;
	}
	t1 = sys_timer_ms();
	say(1, "%d traps in %u ms, end exit=%03x => %u ns per round trip\n", traps, (unsigned)(t1 - t0), c.exit,
		(unsigned)((uint64_t)(t1 - t0) * 1000000ULL / (traps ? (unsigned)traps : 1)));
	free(cb);
}


/* quickened getfield handled in assembly: loop of 200000 x (aload_0, qgetfield, pop) against the same loop with nops */
static void quickcost(void) {
	static const uint8_t loop_q[]  = { 0x2a, 0xe0, 3, 0, 0x57, 0x84, 1, 0xff, 0x1b, 0x9d, 0xff, 0xf7, 0xac };
	static const uint8_t loop_n[]  = { 0x2a, 0x00, 0, 0, 0x57, 0x84, 1, 0xff, 0x1b, 0x9d, 0xff, 0xf7, 0xac };
	int N = 200000, k; jzctx c; uint32_t t0, t1, dq = 0, dn = 0;
	say(1, "== quickened getfield in assembly\n");
	for (k = 0; k < 2; k++) {
		memset(&c, 0, sizeof c);
		memcpy(code, k ? loop_n : loop_q, sizeof loop_q);
		arr[3] = 1234;
		loc[0] = (uint32_t)(uintptr_t)arr; loc[1] = (uint32_t)N;
		c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = 1;
		t0 = sys_timer_ms(); run1(&c); t1 = sys_timer_ms();
		if (k) dn = t1 - t0; else dq = t1 - t0;
		say(1, "%s: %u ms exit=%03x\n", k ? "nop loop " : "quick loop", (unsigned)(t1 - t0), c.exit);
	}
	say(1, "=> about %u ns per quickened getfield (including its trap and re-entry)\n",
		(unsigned)(((uint64_t)(dq > dn ? dq - dn : 0) * 1000000ULL) / (uint32_t)N));
}

/* ---- exact integer semantics of the hardware ops (only mismatches are printed) ---- */
static int32_t sem_ref(int op, int32_t a, int32_t b) {
	uint32_t ua = (uint32_t)a, ub = (uint32_t)b;
	switch (op) {
	case 0x60: return (int32_t)(ua + ub);
	case 0x64: return (int32_t)(ua - ub);
	case 0x68: return (int32_t)(ua * ub);
	case 0x78: return (int32_t)(ua << (b & 31));
	case 0x7a: return a >> (b & 31);
	case 0x7c: return (int32_t)(ua >> (b & 31));
	case 0x7e: return a & b;
	case 0x80: return a | b;
	case 0x82: return a ^ b;
	case 0x74: return (int32_t)(0u - ua);
	case 0x91: return (int8_t)a;
	case 0x92: return (uint16_t)a;
	case 0x93: return (int16_t)a;
	}
	return 0;
}

static void semantics(void) {
	static const int32_t va[] = { 0, 1, -1, 0x7fffffff, (int32_t)0x80000000, 0x12345678, (int32_t)0x80000001, (int32_t)0xdeadbeef, 255, 65536 };
	static const int32_t vb[] = { 0, 1, 31, 32, 33, 35, -1, 64, 255, 256, 257, -32, 65536, (int32_t)0x80000000, 7 };
	static const int bin[] = { 0x60, 0x64, 0x68, 0x78, 0x7a, 0x7c, 0x7e, 0x80, 0x82 };
	static const int un[] = { 0x74, 0x91, 0x92, 0x93 };
	unsigned i, j, k; int bad = 0, total = 0;
	say(1, "== integer semantics (mismatches only)\n");
	for (k = 0; k < sizeof bin / sizeof bin[0]; k++)
		for (i = 0; i < sizeof va / sizeof va[0]; i++)
			for (j = 0; j < sizeof vb / sizeof vb[0]; j++) {
				jzctx c; int32_t got, want = sem_ref(bin[k], va[i], vb[j]);
				memset(&c, 0, sizeof c); memset(code, 0xac, sizeof code); code[0] = (uint8_t)bin[k];
				stk[16] = (uint32_t)va[i]; stk[17] = (uint32_t)vb[j];
				c.fp = loc; c.sp = stk + 18; c.pc = code; c.has_l0 = 1;
				run1(&c); got = (int32_t)stk[16]; total++;
				if (got != want || c.exit != 0x1ac) {
					if (bad++ < 30) say(1, "op %02x %08x,%08x: got %08x want %08x exit=%03x\n", bin[k], (unsigned)va[i], (unsigned)vb[j], (unsigned)got, (unsigned)want, c.exit);
				}
			}
	for (k = 0; k < sizeof un / sizeof un[0]; k++)
		for (i = 0; i < sizeof va / sizeof va[0]; i++) {
			jzctx c; int32_t got, want = sem_ref(un[k], va[i], 0);
			memset(&c, 0, sizeof c); memset(code, 0xac, sizeof code); code[0] = (uint8_t)un[k];
			stk[16] = (uint32_t)va[i];
			c.fp = loc; c.sp = stk + 17; c.pc = code; c.has_l0 = 1;
			run1(&c); got = (int32_t)stk[16]; total++;
			if (got != want || c.exit != 0x1ac) {
				if (bad++ < 30) say(1, "op %02x %08x: got %08x want %08x exit=%03x\n", un[k], (unsigned)va[i], (unsigned)got, (unsigned)want, c.exit);
			}
		}
	say(1, "semantics: %d cases, %d mismatches\n", total, bad);
}

/* ---- stores into arrays: truncation and neighbours ---- */
static void storechk(void) {
	static const struct { int op; const char *name; int es; } t[] = { { 0x54, "bastore", 1 }, { 0x55, "castore", 2 }, { 0x56, "sastore", 2 }, { 0x4f, "iastore", 4 } };
	unsigned k; int i;
	say(1, "== array stores (value 0x1a2b3c4d at index 1, neighbours 0xaa..)\n");
	for (k = 0; k < 4; k++) {
		jzctx c; uint8_t *e;
		memset(&c, 0, sizeof c);
		for (i = 0; i < 8; i++) arr[i] = 0xaaaaaaaau;
		arr[1] = 8;
		memset(code, 0xac, sizeof code); code[0] = (uint8_t)t[k].op;
		stk[16] = (uint32_t)(uintptr_t)arr; stk[17] = 1; stk[18] = 0x1a2b3c4d;
		c.fp = loc; c.sp = stk + 19; c.pc = code; c.has_l0 = 1;
		run1(&c);
		e = (uint8_t *)(arr + 2) + t[k].es;
		say(1, "%s: exit=%03x r6%+d elem[1]=%x (", t[k].name, c.exit, (int)(c.sp - (stk + 16)),
			t[k].es == 1 ? e[0] : t[k].es == 2 ? (e[0] | e[1] << 8) : (uint32_t)(e[0] | e[1] << 8 | e[2] << 16 | (uint32_t)e[3] << 24));
		say(1, "elem[0]=%x elem[2]=%x)\n", ((uint8_t *)(arr + 2))[t[k].es - 1], ((uint8_t *)(arr + 2))[2 * t[k].es]);
	}
}

/* ---- the quickened field handlers: stack depth and value ---- */
static void quickchk(void) {
	jzctx c;
	say(1, "== quickened field handlers\n");
	arr[3] = 0x5151;
	memset(&c, 0, sizeof c); memset(code, 0xac, sizeof code); code[0] = 0xe0; code[1] = 3; code[2] = 0;
	stk[16] = (uint32_t)(uintptr_t)arr;
	c.fp = loc; c.sp = stk + 17; c.pc = code; c.has_l0 = 1; run1(&c);
	say(1, "qgetfield: exit=%03x r6%+d top=%x (want r6+0 top 5151)\n", c.exit, (int)(c.sp - (stk + 17)), stk[16]);
	memset(&c, 0, sizeof c); memset(code, 0xac, sizeof code); code[0] = 0xe1; code[1] = 4; code[2] = 0;
	arr[4] = 0; stk[16] = (uint32_t)(uintptr_t)arr; stk[17] = 0x7777;
	c.fp = loc; c.sp = stk + 18; c.pc = code; c.has_l0 = 1; run1(&c);
	say(1, "qputfield: exit=%03x r6%+d arr[4]=%x (want r6-2 arr[4] 7777)\n", c.exit, (int)(c.sp - (stk + 18)), arr[4]);
	memset(&c, 0, sizeof c); memset(code, 0xac, sizeof code); code[0] = 0xe0; code[1] = 3; code[2] = 0;
	stk[16] = 0; c.fp = loc; c.sp = stk + 17; c.pc = code; c.has_l0 = 1; run1(&c);
	say(1, "qgetfield null: exit=%03x (want 000)\n", c.exit);
}

/* realistic sequences: the operands are pushed by the hardware itself, memory stack pre-filled with zeros */
static void quickseq(void) {
	static const uint8_t s1[] = { 0x2a, 0xe0, 3, 0, 0xac };                       /* aload_0 qgetfield */
	static const uint8_t s2[] = { 0x2a, 0x10, 77, 0xe1, 4, 0, 0xac };             /* aload_0 bipush 77 qputfield */
	static const uint8_t s3[] = { 0x2a, 0x59, 0xe0, 3, 0, 0x04, 0x60, 0xe1, 3, 0, 0xac }; /* this.f += 1 */
	static const uint8_t s4[] = { 0x2a, 0xe0, 3, 0, 0x2a, 0xe0, 3, 0, 0x60, 0x2a, 0xe1, 4, 0, 0xac };  /* a = f+f (stack order check: putfield expects obj first, so this one pushes obj last) */
	jzctx c; int i;
	say(1, "== quickened field sequences (hardware pushes the operands)\n");
	arr[3] = 100; arr[4] = 0;
	for (i = 0; i < 32; i++) stk[i] = 0;
	memset(&c, 0, sizeof c); memset(code, 0xac, sizeof code); memcpy(code, s1, sizeof s1);
	loc[0] = (uint32_t)(uintptr_t)arr; c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = 1; run1(&c);
	say(1, "aload_0,qget: exit=%03x top=%u (want 100) r6%+d (want +1)\n", c.exit, stk[16], (int)(c.sp - (stk + 16)));
	for (i = 0; i < 32; i++) stk[i] = 0;
	memset(&c, 0, sizeof c); memset(code, 0xac, sizeof code); memcpy(code, s2, sizeof s2);
	c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = 1; run1(&c);
	say(1, "aload_0,bipush,qput: exit=%03x arr[4]=%u (want 77) r6%+d (want +0)\n", c.exit, arr[4], (int)(c.sp - (stk + 16)));
	for (i = 0; i < 32; i++) stk[i] = 0;
	memset(&c, 0, sizeof c); memset(code, 0xac, sizeof code); memcpy(code, s3, sizeof s3);
	c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = 1; run1(&c);
	say(1, "this.f+=1: exit=%03x arr[3]=%u (want 101) r6%+d (want +0)\n", c.exit, arr[3], (int)(c.sp - (stk + 16)));
	(void)s4;
	/* the same, 1000 times in a loop: sum of f over iterations */
	{
		static const uint8_t lp[] = { 0x2a, 0x59, 0xe0, 3, 0, 0x04, 0x60, 0xe1, 3, 0,   /* f++ */
			0x84, 1, 0xff, 0x1b, 0x9d, 0xff, 0xf2, 0xac };                                    /* i--, loop */
		for (i = 0; i < 32; i++) stk[i] = 0;
		arr[3] = 0; loc[1] = 1000;
		memset(&c, 0, sizeof c); memset(code, 0xac, sizeof code); memcpy(code, lp, sizeof lp);
		c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = 1; run1(&c);
		say(1, "loop f++ x1000: exit=%03x f=%u (want 1000) r6%+d (want +0)\n", c.exit, arr[3], (int)(c.sp - (stk + 16)));
	}
}

static void run_nf(jzctx *c) {
	c->table = table; c->cfg_main = MAINCFG; c->cfg_arr = ARRCFG; c->enable = 1;
	jz_run(c);
}

static void put64(uint32_t *p, int64_t v) { p[0] = (uint32_t)v; p[1] = (uint32_t)((uint64_t)v >> 32); }
static int64_t get64(const uint32_t *p) { return (int64_t)(((uint64_t)p[1] << 32) | p[0]); }

/* ---- 6. long semantics (word order, my VM keeps the low word at the lower address) ---- */
static void longs(void) {
	static const struct { const char *n; uint8_t op; int bin; } t[] = {
		{ "ladd", 0x61, 1 }, { "lsub", 0x65, 1 }, { "lmul", 0x69, 1 }, { "land", 0x7f, 1 },
		{ "lor", 0x81, 1 }, { "lxor", 0x83, 1 }, { "lneg", 0x75, 0 } };
	int64_t A = 0x00000001FFFFFFFFLL, B = 0x00000000FFFFFFF3LL, want;
	unsigned k; int i;
	say(1, "== longs (A=00000001ffffffff B=00000000fffffff3, carries matter)\n");
	for (k = 0; k < sizeof t / sizeof t[0]; k++) {
		jzctx c; int64_t got;
		memset(&c, 0, sizeof c);
		for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
		put64(stk + 12, A); put64(stk + 14, B);
		memset(code, 0xac, sizeof code); code[0] = t[k].op;
		c.fp = loc; c.sp = stk + (t[k].bin ? 16 : 14); c.pc = code; c.has_l0 = 1;
		run1(&c);
		switch (t[k].op) {
		case 0x61: want = (int64_t)((uint64_t)A + (uint64_t)B); break;
		case 0x65: want = (int64_t)((uint64_t)A - (uint64_t)B); break;
		case 0x69: want = (int64_t)((uint64_t)A * (uint64_t)B); break;
		case 0x7f: want = A & B; break;
		case 0x81: want = A | B; break;
		case 0x83: want = A ^ B; break;
		default: want = (int64_t)(0 - (uint64_t)A); break;
		}
		got = t[k].bin ? get64(stk + 12) : get64(stk + 12 + 2);
		if (!t[k].bin) got = get64(stk + 12);
		say(1, "%s: exit=%03x r6%+d got %08x%08x want %08x%08x %s\n", t[k].n, c.exit,
			(int)(c.sp - (stk + (t[k].bin ? 16 : 14))), (unsigned)(got >> 32), (unsigned)got,
			(unsigned)(want >> 32), (unsigned)want, got == want ? "ok" : "WRONG");
	}
	{ /* lcmp, i2l, l2i */
		jzctx c; memset(&c, 0, sizeof c);
		for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
		put64(stk + 12, A); put64(stk + 14, B);
		memset(code, 0xac, sizeof code); code[0] = 0x94;
		c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = 1; run1(&c);
		say(1, "lcmp: exit=%03x r6%+d top=%d (want 1)\n", c.exit, (int)(c.sp - (stk + 16)), (int)stk[12]);
		memset(&c, 0, sizeof c);
		for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
		stk[14] = (uint32_t)-5;
		memset(code, 0xac, sizeof code); code[0] = 0x85;
		c.fp = loc; c.sp = stk + 15; c.pc = code; c.has_l0 = 1; run1(&c);
		say(1, "i2l(-5): exit=%03x r6%+d mem[14],[15]=%x %x (want fffffffb ffffffff)\n", c.exit, (int)(c.sp - (stk + 15)), stk[14], stk[15]);
		memset(&c, 0, sizeof c);
		for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
		put64(stk + 12, A);
		memset(code, 0xac, sizeof code); code[0] = 0x88;
		c.fp = loc; c.sp = stk + 14; c.pc = code; c.has_l0 = 1; run1(&c);
		say(1, "l2i: exit=%03x r6%+d mem[12]=%x (want 9abcdef0)\n", c.exit, (int)(c.sp - (stk + 14)), stk[12]);
	}
	{ /* long arrays: element i at words 2+2i, low word first */
		static uint32_t la[2 + 8]; int64_t A = 0x123456789ABCDEF0LL, B = 0x0F0F0F0F00000007LL;
		jzctx c; int64_t got;
		memset(&c, 0, sizeof c);
		la[1] = 4; put64(la + 2, 1); put64(la + 4, A); put64(la + 6, 3); put64(la + 8, 4);
		for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
		stk[14] = (uint32_t)(uintptr_t)la; stk[15] = 1;
		memset(code, 0xac, sizeof code); code[0] = 0x2f;
		c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = 1; run1(&c);
		got = get64(stk + 14);
		say(1, "laload[1]: exit=%03x r6%+d got %08x%08x want %08x%08x %s\n", c.exit, (int)(c.sp - (stk + 16)),
			(unsigned)(got >> 32), (unsigned)got, (unsigned)(A >> 32), (unsigned)A, got == A ? "ok" : "WRONG");
		memset(&c, 0, sizeof c);
		for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
		stk[10] = (uint32_t)(uintptr_t)la; stk[11] = 2; put64(stk + 12, B);
		memset(code, 0xac, sizeof code); code[0] = 0x50;
		c.fp = loc; c.sp = stk + 14; c.pc = code; c.has_l0 = 1; run1(&c);
		got = get64(la + 6);
		say(1, "lastore[2]: exit=%03x r6%+d la[2]=%08x%08x want %08x%08x %s\n", c.exit, (int)(c.sp - (stk + 14)),
			(unsigned)(got >> 32), (unsigned)got, (unsigned)(B >> 32), (unsigned)B, got == B ? "ok" : "WRONG");
	}
}

/* ---- 7. local variable 0 handling ---- */
static void local0(void) {
	jzctx c; int i;
	static const uint8_t p1[] = { 0x10, 42, 0x3b, 0xac };           /* bipush 42; istore_0 */
	static const uint8_t p2[] = { 0x84, 0x00, 0x05, 0xac };         /* iinc 0 5 */
	static const uint8_t p3[] = { 0x1a, 0x1a, 0x60, 0x3b, 0xac };   /* iload_0 iload_0 iadd istore_0 */
	say(1, "== local variable 0\n");
	for (i = 0; i < 3; i++) {
		const uint8_t *p = i == 0 ? p1 : i == 1 ? p2 : p3;
		int hl;
		for (hl = 0; hl < 2; hl++) {
			memset(&c, 0, sizeof c);
			memset(code, 0xac, sizeof code); memcpy(code, p, 5);
			loc[0] = 7; for (int j = 0; j < 32; j++) stk[j] = 0;
			c.fp = loc; c.sp = stk + 16; c.pc = code; c.has_l0 = hl; run1(&c);
			say(1, "l0 prog%d writeback=%d: exit=%03x mem loc[0]=%d r4=%d\n", i, hl, c.exit, (int)loc[0], (int)c.r4out);
		}
	}
}

/* ---- 8. cache coherence and the real hand-over cost (no cache flush) ---- */
static void coherence(void) {
	int N = 20000, i, traps = 0, bad = 0; jzctx c; uint32_t t0, t1;
	int plat_can_alloc(size_t n);
	uint8_t *cb = plat_can_alloc((size_t)(8 * N + 8 + 256)) ? (uint8_t*)malloc(8 * N + 8) : NULL;
	say(1, "== coherence + hand-over cost without cache flushing\n");
	if (!cb) return;
	/* iload_1 iload_2 iadd istore_1 ; checkcast ; (C adds to loc[2] on every trap) */
	for (i = 0; i < N; i++) { uint8_t *q = cb + 7 * i; q[0] = 0x1b; q[1] = 0x1c; q[2] = 0x60; q[3] = 0x3c; q[4] = 0xc0; q[5] = 0; q[6] = 0; }
	cb[7 * N] = 0xac;
	memset(&c, 0, sizeof c);
	for (i = 0; i < 32; i++) stk[i] = 0;
	loc[0] = 0; loc[1] = 0; loc[2] = 1;
	c.fp = loc; c.sp = stk + 16; c.pc = cb; c.has_l0 = 1;
	sync_caches();
	t0 = sys_timer_ms();
	for (;;) {
		run_nf(&c);
		if (c.exit == 0x1c0) {
			traps++;
			if ((int)loc[1] != traps * 0 + (int)((traps) * (traps + 1) / 2 + 0) - 0 && 0) bad++;
			loc[2] += 1;            /* C writes a local, hardware must see it */
			c.pc += 3; continue;
		}
		break;
	}
	t1 = sys_timer_ms();
	{ /* loc[1] = sum_{k=1..N} (1+ (k-1)) where loc[2] was 1 at k=1 and +1 each trap => N(N+1)/2 */
		int want = N * (N + 1) / 2;
		say(1, "coherence: %d traps, final exit=%03x loc[1]=%d want %d %s\n", traps, c.exit, (int)loc[1], want, (int)loc[1] == want ? "ok" : "MISMATCH");
	}
	say(1, "no-flush hand-over: %d traps in %u ms => %u ns per round trip (incl. 4 bytecodes in hardware)\n", traps,
		(unsigned)(t1 - t0), (unsigned)((uint64_t)(t1 - t0) * 1000000ULL / (traps ? (unsigned)traps : 1)));
	(void)bad;
	free(cb);
}


/* ---- 9. two-word moves: lload/lstore/lconst/dup2 (word order must match this VM) ---- */
static void longmoves(void) {
	jzctx c; int i;
	say(1, "== long moves (words are printed low-address first)\n");
	memset(&c, 0, sizeof c);
	for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
	loc[0] = 0; loc[1] = 0x11; loc[2] = 0x22; loc[3] = 0;
	memset(code, 0xac, sizeof code); code[0] = 0x1f;      /* lload_1 */
	c.fp = loc; c.sp = stk + 16; c.pc = code; run1(&c);
	say(1, "lload_1 (locals 11,22): exit=%03x r6%+d stack %x %x (want 11 22)\n", c.exit, (int)(c.sp - (stk + 16)), stk[16], stk[17]);
	memset(&c, 0, sizeof c);
	for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
	stk[14] = 0xaa; stk[15] = 0xbb; loc[1] = loc[2] = 0;
	memset(code, 0xac, sizeof code); code[0] = 0x40;      /* lstore_1 */
	c.fp = loc; c.sp = stk + 16; c.pc = code; run1(&c);
	say(1, "lstore_1 (stack aa,bb): exit=%03x r6%+d locals[1],[2]=%x %x (want aa bb)\n", c.exit, (int)(c.sp - (stk + 16)), loc[1], loc[2]);
	memset(&c, 0, sizeof c);
	for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
	memset(code, 0xac, sizeof code); code[0] = 0x0a;      /* lconst_1 */
	c.fp = loc; c.sp = stk + 16; c.pc = code; run1(&c);
	say(1, "lconst_1: exit=%03x r6%+d stack %x %x (want 1 0)\n", c.exit, (int)(c.sp - (stk + 16)), stk[16], stk[17]);
	memset(&c, 0, sizeof c);
	for (i = 0; i < 32; i++) stk[i] = 0xdead0000 + i;
	stk[14] = 0x31; stk[15] = 0x32; stk[13] = 0x30;
	memset(code, 0xac, sizeof code); code[0] = 0x5d;      /* dup2_x1 */
	c.fp = loc; c.sp = stk + 16; c.pc = code; run1(&c);
	say(1, "dup2_x1 (30 31 32): exit=%03x r6%+d stack %x %x %x %x %x (want 31 32 30 31 32)\n", c.exit, (int)(c.sp - (stk + 16)),
		stk[13], stk[14], stk[15], stk[16], stk[17]);
}

int jz_probe(const char *path) {
	uint32_t id = 0;
	rep = path ? fopen(path, "wb") : NULL;
	table_init();
	id = jz_id();
	say(1, "jazelle id = %08x\n", (unsigned)id);
	if (!id) { say(1, "no Jazelle hardware\n"); if (rep) fclose(rep); return 1; }
	longmoves(); survey(); stackentry(); excs(); arrays(); speed(); quickcost(); quickchk(); quickseq(); semantics(); storechk(); longs(); local0(); coherence();
	say(1, "done, %d lines%s\n", rep_lines, rep ? " (details in the report file)" : "");
	jz_off();
	if (rep) fclose(rep);
	return 0;
}
