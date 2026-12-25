/* fpjvm phone front-end: platform hooks, config file, RAM sizing, display pacing. */
#ifndef LIBC_SDIO
#define LIBC_SDIO 0
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "syscode.h"
#include "vm.h"
#include "fontdata.h"
#include "platform.h"
#include "fp_font.h"
#include "fp_menu.h"

typedef uint32_t fpj_jmp_buf[12];
__attribute__((returns_twice)) extern int fpj_setjmp(fpj_jmp_buf env);
__attribute__((noreturn)) extern void fpj_longjmp(fpj_jmp_buf env, int val);

extern const char *vm_platform;
extern void loader_reset(void);
extern void interp_reset(void);
extern void thread_reset(void);
extern void natives_reset(void);
extern void gfx_swap_reset(void);
extern void m3g_reset(void);
extern void jz_shutdown(void);

static volatile int in_menu_mode;
static fpj_jmp_buf menu_jmp;
static volatile int menu_exit_code;
static volatile int fatal_shown;

/* ------------------------------------------------------------ platform */
uint64_t plat_time_ms(void) {
	static uint32_t last; static uint32_t hi;
	uint32_t t = sys_timer_ms();
	if (t < last) hi++;
	last = t;
	return (uint64_t)hi << 32 | t;
}
static void console_put(const char *buf, int n);
static int con_gfx; static void con_draw(void);
#if LIBC_SDIO >= 3
#include <stdarg.h>
/* On SD boot libc's stdout goes nowhere, so route messages to the on-screen console. */
static int con_printf(const char *fmt, ...) {
	char b[160]; va_list ap; int n;
	va_start(ap, fmt); n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
	if (n > (int)sizeof b - 1) n = sizeof b - 1;
	if (n > 0) console_put(b, n);
	return n;
}
#define printf con_printf
#define fflush(x) ((void)0)
#endif
void plat_write(int fd, const char *buf, int n) {
#if LIBC_SDIO >= 3
	(void)fd;
	console_put(buf, n);
#else
	fwrite(buf, 1, n, fd == 2 ? stderr : stdout);
#endif
}
static void wait_key_sd(void);
void plat_exit(int code) {
	if (code) { con_gfx = 0; con_draw(); }
	jz_report(); jz_shutdown(); fflush(stdout); fflush(stderr);
	if (code) { wait_key_sd(); fatal_shown = 1; }
	if (in_menu_mode) { menu_exit_code = code; fpj_longjmp(menu_jmp, 1); }
	exit(code);
}
extern unsigned pf_idle_ms, pf_idle_n; unsigned pf_yh_n[34], pf_yh_ms[34], pf_idle_tid_ms[16]; extern unsigned pf_wake_tid;
uint64_t plat_time_ms(void);
extern void diag_pump_keys(void);
void plat_yield_ms(uint32_t ms) {
	uint64_t t = plat_time_ms();
	uint32_t rem = ms;
	do {
		uint32_t chunk = rem > 12 ? 12 : rem;
		fpj_usb_pump();
		diag_pump_keys();
		if (chunk) sys_wait_ms(chunk);
		rem = rem > chunk ? rem - chunk : 0;
	} while (rem > 0);
	diag_pump_keys();
	unsigned d = (unsigned)(plat_time_ms() - t);
	pf_idle_ms += d; pf_idle_n++;
	unsigned b = ms > 32 ? 33 : ms;
	pf_yh_n[b]++; pf_yh_ms[b] += d;
	pf_idle_tid_ms[pf_wake_tid & 15] += d;
}

/* ------------------------------------------------------------ config */
#if LIBC_SDIO >= 3
/* Absolute paths: the menu usually starts us with "--dir games/j2me". */
#define DEF_CFG "/fpbin/fpjvm.cfg"
#define DEF_CP "/fpbin/fpjvm_rt.jar"
#define DEF_DATA "/fpbin/"
#else
#define DEF_CFG "fpjvm.cfg"
#define DEF_CP "fpjvm_rt.jar"
#define DEF_DATA ""
#endif

static struct cfg {
	char lcd_res[24], midlet_res[24], scale[16], fps[16], jazelle[8], jz_excl[80], cp[200], data_dir[96], app_props[200];
	char dir[8], dir_keys[8], swap_file[64], lcd_cmds[96], platform[32];
	int data_folders, vsync, fps_log, err_log, key_log, heap_kb, meta_kb, tstack_kb, reserve_kb, swap, swap_kb;
};
static const struct cfg default_cfg_vals = {
	.lcd_res = "auto", .midlet_res = "auto", .scale = "fit", .fps = "auto", .jazelle = "auto",
	.cp = DEF_CP, .data_dir = DEF_DATA, .dir = "0", .dir_keys = "auto", .swap_file = DEF_DATA "fpjvm.swp",
	.platform = "Nokia6300",
	.data_folders = 1, .vsync = 1, .reserve_kb = 384, .swap = 0, .swap_kb = 2048
};
static struct cfg cfg = {
	.lcd_res = "auto", .midlet_res = "auto", .scale = "fit", .fps = "auto", .jazelle = "auto",
	.cp = DEF_CP, .data_dir = DEF_DATA, .dir = "0", .dir_keys = "auto", .swap_file = DEF_DATA "fpjvm.swp",
	.platform = "Nokia6300",
	.data_folders = 1, .vsync = 1, .reserve_kb = 384, .swap = 0, .swap_kb = 2048
};

#ifndef WITH_DRAWTEST
#define WITH_DRAWTEST 0
#endif
#ifndef WITH_JZPROBE
#define WITH_JZPROBE 0
#endif
#ifndef WITH_BENCH
#define WITH_BENCH 0
#endif

static const char default_cfg[] =
"lcd_resolution = auto\n"
"midlet_resolution = auto\n"
"scale = fit\n"
"draw_direction = 0\n"
"draw_direction_keys = auto\n"
"fps_limit = auto\n"
"vsync = 1\n"
"lcd_commands = \n"
"swap = 0\n"
"swap_file = " DEF_DATA "fpjvm.swp\n"
"swap_kb = 4096\n"
"fps_log = 0\n"
"err_log = 0\n"
"key_log = 0\n"
"heap_kb = auto\n"
"meta_kb = auto\n"
"thread_stack_kb = auto\n"
"reserve_kb = 384\n"
"jazelle = auto\n"
"jazelle_exclude = \n"
"app_properties = \n"
"classpath = " DEF_CP "\n"
"data_dir = " DEF_DATA "\n"
"data_folders = 1\n"
"diagonal_keys = 0\n"
"dump_poly = 0\n"
"m3g_res_div = 0\n"
"m3g_skip_tiny = 0\n"
"m3g_affine = 0\n"
"m3d_all_float = 0\n";

extern int gfx_diag_keys, gfx_dump_poly, m3g_res_div, m3g_skip_tiny, m3g_affine, m3d_all_float;
static void set_str(char *d, size_t n, const char *s) {
	size_t l = strlen(s);
	if (l >= n) l = n - 1;
	memcpy(d, s, l); d[l] = 0;
}
static int num_or_auto(const char *v) { return strcmp(v, "auto") ? atoi(v) : 0; }

static void cfg_apply(const char *k, const char *v) {
	if (!strcmp(k, "lcd_resolution")) set_str(cfg.lcd_res, sizeof cfg.lcd_res, v);
	else if (!strcmp(k, "midlet_resolution")) set_str(cfg.midlet_res, sizeof cfg.midlet_res, v);
	else if (!strcmp(k, "scale")) set_str(cfg.scale, sizeof cfg.scale, v);
	else if (!strcmp(k, "fps_limit")) set_str(cfg.fps, sizeof cfg.fps, v);
	else if (!strcmp(k, "jazelle")) set_str(cfg.jazelle, sizeof cfg.jazelle, v);
	else if (!strcmp(k, "jazelle_exclude")) set_str(cfg.jz_excl, sizeof cfg.jz_excl, v);
	else if (!strcmp(k, "app_properties")) set_str(cfg.app_props, sizeof cfg.app_props, v);
	else if (!strcmp(k, "classpath")) set_str(cfg.cp, sizeof cfg.cp, v);
	else if (!strcmp(k, "data_dir")) set_str(cfg.data_dir, sizeof cfg.data_dir, v);
	else if (!strcmp(k, "data_folders")) cfg.data_folders = atoi(v);
	else if (!strcmp(k, "diagonal_keys")) gfx_diag_keys = atoi(v);
	else if (!strcmp(k, "dump_poly")) gfx_dump_poly = atoi(v);
	else if (!strcmp(k, "m3g_res_div")) m3g_res_div = atoi(v);
	else if (!strcmp(k, "m3g_skip_tiny")) m3g_skip_tiny = atoi(v);
	else if (!strcmp(k, "m3g_affine")) m3g_affine = atoi(v);
	else if (!strcmp(k, "m3d_all_float")) m3d_all_float = atoi(v);
	else if (!strcmp(k, "draw_direction")) set_str(cfg.dir, sizeof cfg.dir, v);
	else if (!strcmp(k, "draw_direction_keys")) set_str(cfg.dir_keys, sizeof cfg.dir_keys, v);
	else if (!strcmp(k, "rotate") || !strcmp(k, "rotate_mode") || !strcmp(k, "rotate_keys")) (void)0;   /* old options, ignored */
	else if (!strcmp(k, "lcd_commands")) set_str(cfg.lcd_cmds, sizeof cfg.lcd_cmds, v);
	else if (!strcmp(k, "swap")) cfg.swap = atoi(v);
	else if (!strcmp(k, "swap_file")) set_str(cfg.swap_file, sizeof cfg.swap_file, v);
	else if (!strcmp(k, "swap_kb")) cfg.swap_kb = atoi(v);
	else if (!strcmp(k, "vsync")) cfg.vsync = atoi(v);
	else if (!strcmp(k, "fps_log")) cfg.fps_log = atoi(v);
	else if (!strcmp(k, "err_log")) cfg.err_log = atoi(v);
	else if (!strcmp(k, "key_log")) cfg.key_log = atoi(v);
	else if (!strcmp(k, "heap_kb")) cfg.heap_kb = num_or_auto(v);
	else if (!strcmp(k, "meta_kb")) cfg.meta_kb = num_or_auto(v);
	else if (!strcmp(k, "thread_stack_kb")) cfg.tstack_kb = num_or_auto(v);
	else if (!strcmp(k, "reserve_kb")) cfg.reserve_kb = atoi(v);
	else if (!strcmp(k, "platform")) set_str(cfg.platform, sizeof cfg.platform, v);
	else printf("fpjvm.cfg: unknown key '%s'\n", k);
}

extern int swap_on; extern char swap_path[96]; extern uint32_t swap_cap; extern void swap_setup(void);
static int cfg_missing;
static void cfg_create(const char *path) {
	FILE *f = fopen(path, "wb");
	if (f) { fwrite(default_cfg, 1, sizeof default_cfg - 1, f); fclose(f); printf("created %s\n", path); }
	else printf("no %s (using defaults)\n", path);
	fflush(stdout);
}
#if LIBC_SDIO >= 3
extern int plat_file_rename(const char *oldpath, const char *newpath);
#endif
static void cfg_load(const char *path) {
	FILE *f = fopen(path, "rb");
	char *buf, *p, *end; long n;
	if (!f) {
#if LIBC_SDIO >= 3
		/* Recover backup if power was lost during settings save */
		char bak[128]; size_t l = strlen(path);
		if (l >= 4 && l < sizeof bak - 4 && (!strcmp(path + l - 4, ".cfg") || !strcmp(path + l - 4, ".CFG"))) {
			memcpy(bak, path, l - 4); memcpy(bak + l - 4, ".bak", 5);
			f = fopen(bak, "rb");
			if (f) {
				fclose(f);
				plat_file_rename(bak, path);
				f = fopen(path, "rb");
			}
		}
#endif
		if (!f) { cfg_missing = 1; return; }
	}
	if (!plat_can_alloc(16385 + 512)) { fclose(f); return; }
	buf = malloc(16385); n = buf ? (long)fread(buf, 1, 16384, f) : 0; fclose(f);
	if (!buf) return;
	buf[n] = 0;
	for (p = buf; *p; p = end) {
		char *k, *v, *e;
		end = p; while (*end && *end != '\n') end++;
		if (*end) *end++ = 0;
		e = strchr(p, '#'); if (e) *e = 0;
		v = strchr(p, '='); if (!v) continue;
		*v++ = 0; k = p;
		while (*k == ' ' || *k == '\t') k++;
		e = k + strlen(k); while (e > k && (e[-1] <= ' ')) *--e = 0;
		while (*v == ' ' || *v == '\t') v++;
		e = v + strlen(v); while (e > v && (e[-1] <= ' ')) *--e = 0;
		if (*k) cfg_apply(k, v);
	}
	free(buf);
}

void fpjvm_cfg_reload(void) {
	cfg = default_cfg_vals;
	vm_platform = cfg.platform;
	cfg_missing = 0;
	gfx_diag_keys = 0;
	gfx_dump_poly = 0;
	m3g_res_div = 0;
	m3g_skip_tiny = 0;
	m3g_affine = 0;
	m3d_all_float = 0;
	cfg_load(DEF_CFG);
}

static int parse_res(const char *s, int *w, int *h) {
	char *e; long a = strtol(s, &e, 10), b;
	if (e == s || (*e != 'x' && *e != 'X')) return 0;
	b = strtol(e + 1, &e, 10);
	if (a < 16 || b < 16 || a > 1024 || b > 1024) return 0;
	*w = a; *h = b; return 1;
}

/* ------------------------------------------------------------ display */
static uint16_t *framebuf; static void *framebuf_mem;
static unsigned lcd_w, lcd_h, fb_w, fb_h;
static uint32_t refresh_milli;  /* LCD refresh rate in mHz */
static uint32_t period_us, deadline_us;
static int refresh_busy;
static char con_lines[24][41]; static int con_n, con_col;
static int con_gfx;          /* the midlet has started drawing: log lines no longer pop up over it */
static int con_view;         /* console currently shown (key combination) */
static uint16_t *con_buf; static void *con_mem;
static void con_draw(void);
static void con_toggle(void);

static uint32_t now_us(void) { return sys_timer_ms() * 1000u; }

static void lcd_wait_any(void) {
	if (!(sys_data.mac & 0x100u)) fpj_lcdc_wait_frame();
	else sys_wait_refresh();
}
static uint32_t measure_refresh(void) {
	uint32_t t0, t1, n = 0;
	if (!(sys_data.mac & 0x100u)) { fp_lcd_flush(); fp_lcd_wait(); }
	else { sys_start_refresh(); sys_wait_refresh(); }
	t0 = sys_timer_ms();
	do {
		if (!(sys_data.mac & 0x100u)) { fp_lcd_flush(); fp_lcd_wait(); }
		else { sys_start_refresh(); sys_wait_refresh(); }
		n++; t1 = sys_timer_ms();
	} while (n < 12 || t1 - t0 < 250);
	return (uint32_t)((uint64_t)n * 1000000u / (t1 - t0));
}

extern void sys_lcd_write(int cmd, const uint8_t *d, unsigned n);
extern int gfx_soft_rot;
extern int gfx_present_buf(uint16_t *src, int sw, int sh);
static int key_turn;
/* Extra key turn, same tables as the platform's --rotate (sys_getkeymap): arrows 4..7 and digits 1..9. */
static int key_remap(int a) {
	static const unsigned char tab[4][13] = {
		{ "\004\005\006\007123456789" }, { "\007\006\004\005369258147" },
		{ "\005\004\007\006987654321" }, { "\006\007\005\004741852963" } };
	if (!key_turn) return a;
	if (a >= 4 && a <= 7) return tab[key_turn][a - 4];
	if (a >= 0x31 && a <= 0x39) return tab[key_turn][4 + a - 0x31];
	return a;
}
static int dir_q(const char *v) { int n = atoi(v); if (n >= 90) n /= 90; return n & 3; }
/* draw_direction: the picture is stored turned in the framebuffer, in software. The LCD and the platform
   rotation are never touched. 90 looks like the platform's --rotate 1 would, 270 like --rotate 3. */
static void apply_direction(void) {
	unsigned q = dir_q(cfg.dir);
	if (!q) return;
	gfx_soft_rot = (4 - q) & 3;
	key_turn = strcmp(cfg.dir_keys, "auto") ? dir_q(cfg.dir_keys) : q;   /* turned here, the platform key table is not touched */
	printf("draw direction %u (keys turned %u)\n", q * 90, key_turn);
}
static void lcd_send_cmds(const char *s) {
	while (*s) {
		uint8_t b[33]; int n = 0, cmd = -1; char *e;
		while (*s == ' ' || *s == ';') s++;
		if (!*s) break;
		for (;;) {
			unsigned long v = strtoul(s, &e, 16);
			if (e == s) break;
			if (cmd < 0) cmd = (int)v; else if (n < 32) b[n++] = (uint8_t)v;
			s = e; while (*s == ' ') s++;
			if (*s == ',') s++; else break;
		}
		if (cmd < 0) { s++; continue; }
		sys_lcd_write(cmd, b, n);
		printf("lcd cmd %02x + %d bytes\n", cmd, n);
	}
}
extern int gfx_midlet_w, gfx_midlet_h;
#if WITH_DRAWTEST
static void draw_test(void) {
	static uint16_t pat[160 * 120];
	int x, y, f; uint32_t t0 = sys_timer_ms();
	gfx_midlet_w = (gfx_soft_rot & 1) ? lcd_h : lcd_w; gfx_midlet_h = (gfx_soft_rot & 1) ? lcd_w : lcd_h;
	printf("draw test: LCD %ux%u, soft %d\n", lcd_w, lcd_h, gfx_soft_rot); fflush(stdout);
	for (f = 0; sys_timer_ms() - t0 < 8000; f++) {
		for (y = 0; y < 120; y++) for (x = 0; x < 160; x++) {
			uint16_t c = 0x0000;
			if (x < 20 && y < 20) c = 0xf800;               /* top-left red */
			else if (x >= 140 && y < 20) c = 0x07e0;        /* top-right green */
			else if (x < 20 && y >= 100) c = 0x001f;        /* bottom-left blue */
			else if (x == 0 || y == 0 || x == 159 || y == 119) c = 0xffff;
			else if (x == (f * 3) % 160) c = 0xffe0;
			pat[y * 160 + x] = c;
		}
		while (gfx_present_buf(pat, 160, 120) > 0) sys_wait_ms(1);
	}
}
#endif
static int started;
static void gfx_pace(void) {
	if (!strcmp(cfg.fps, "auto")) period_us = refresh_milli ? 1000000000u / refresh_milli : 0;
	else { int f = atoi(cfg.fps); period_us = f > 0 ? 1000000u / f : 0; }
	deadline_us = now_us();
}
static int gfx_init(void) {
	struct sys_display *d = &sys_data.display;
	int w, h;
	if (strcmp(cfg.lcd_res, "auto") && parse_res(cfg.lcd_res, &w, &h)) {
		d->w2 = w; d->h2 = h;   /* custom panel size */
	} else { d->w2 = d->w1; d->h2 = d->h1; }
	lcd_w = d->w2; lcd_h = d->h2;
	if (refresh_busy) {
		lcd_wait_any();
		refresh_busy = 0;
	}
	if (!framebuf_mem || fb_w != lcd_w || fb_h != lcd_h) {
		if (framebuf_mem) { free(framebuf_mem); framebuf_mem = NULL; }
		framebuf_mem = malloc(lcd_w * lcd_h * 2 + 31);
		if (!framebuf_mem) { fb_w = fb_h = 0; return 0; }
		framebuf = (uint16_t*)(((intptr_t)framebuf_mem + 31) & ~31);
		fb_w = lcd_w; fb_h = lcd_h;
	}
	memset(framebuf, 0, lcd_w * lcd_h * 2);
	fp_menu_fb = framebuf; fp_menu_w = (int)lcd_w; fp_menu_h = (int)lcd_h;
	sys_framebuffer(framebuf);
	if (!started) { sys_start(); started = 1; }
	if (!refresh_milli) refresh_milli = measure_refresh();
	gfx_pace();
	if (con_n || con_col) con_draw();
	return 1;
}

extern int gfx_midlet_w, gfx_midlet_h, gfx_scale_mode, gfx_fps_log, gfx_err_log, gfx_key_log;
extern const char *fs_dir;

/* hooks used by lcdui.c */
uint16_t *plat_fb(int *w, int *h) { *w = lcd_w; *h = lcd_h; return framebuf; }
int plat_ready(void) {
	if (period_us) {
		uint32_t t = now_us();
		if ((int32_t)(deadline_us - t) > 0) { uint32_t ms = (deadline_us - t) / 1000; return ms ? (int)ms : 1; }
	}
	if (refresh_busy && cfg.vsync) {
		lcd_wait_any();
		refresh_busy = 0;
	}
	return 0;
}
int plat_flip(void) {
	uint32_t t = now_us();
	con_gfx = 1;
	if (refresh_busy) {
		lcd_wait_any();
		refresh_busy = 0;
	}
	deadline_us += period_us;
	if ((int32_t)(t - deadline_us) > (int32_t)(period_us * 2)) deadline_us = t;
	if (!(sys_data.mac & 0x100u)) fp_lcd_flush();
	else sys_start_refresh();
	refresh_busy = 1;
	return 0;
}
int plat_key_poll(int *code, int *down) {
	int key, type = sys_event(&key);
	if (type == EVENT_KEYDOWN || type == EVENT_KEYUP) {
		/* dial + power: the power key has no code of its own, it only sets bit 15 on the key pressed while it is held */
		if (type == EVENT_KEYDOWN && key == (0x01 | 0x8000)) con_toggle();
	}
	if (type == EVENT_KEYDOWN || type == EVENT_KEYUP) { *code = key_remap(key & 0x7fff); *down = type == EVENT_KEYDOWN; return 1; }
	if (type == EVENT_QUIT) plat_exit(0);
	return 0;
}

/* Used by the frame-limiter test and non-game screens. */
void gfx_present(void) {
	while (plat_ready() > 0) sys_wait_ms(1);
	plat_flip();
	if (cfg.vsync) { lcd_wait_any(); refresh_busy = 0; }
}

/* Tiny on-screen text console (SD boot has no USB console to read errors from). */
static void con_draw(void) {
	const FontData *f = &fp_fonts[0]; int y, i, lh = f->height + 1, rows = lcd_h / lh;
	uint16_t *fb = con_view && con_buf ? con_buf : framebuf;
	if (!fb) return;
	memset(fb, 0, lcd_w * lcd_h * 2);
	if (rows > 24) rows = 24;
	for (i = 0; i < rows && i <= con_n; i++) {
		const char *s; int x = 2, k;
		int idx = con_n - (rows - 1) + i; if (con_n < rows) idx = i;
		if (idx < 0 || idx > con_n) continue;
		s = con_lines[idx % 24]; y = i * lh;
		for (k = 0; s[k]; k++) {
			unsigned ch = (unsigned char)s[k]; const Glyph *g; int r, c, bs;
			if (ch < 32 || ch > 255) ch = '?';
			g = &f->g[ch - 32]; bs = (g->w + 7) >> 3;
			for (r = 0; r < g->h; r++) for (c = 0; c < g->w; c++) {
				int xx = x + g->xo + c, yy = y + g->yo + r;
				if (xx >= 0 && xx < (int)lcd_w && yy >= 0 && yy < (int)lcd_h && (f->bits[g->off + r * bs + (c >> 3)] & (0x80 >> (c & 7))))
					fb[yy * lcd_w + xx] = 0xffff;
			}
			x += g->adv;
		}
	}
	if (refresh_busy) { lcd_wait_any(); refresh_busy = 0; }
	if (!(sys_data.mac & 0x100u)) { fp_lcd_flush(); fp_lcd_wait(); }
	else { sys_start_refresh(); sys_wait_refresh(); }
}
static void console_put(const char *buf, int n) {
	int i, dirty = 0;
	for (i = 0; i < n; i++) {
		char c = buf[i];
		if (c == '\n') { con_n++; con_col = 0; con_lines[con_n % 24][0] = 0; dirty = 1; }
		else if (c >= 32 && con_col < 40) { con_lines[con_n % 24][con_col++] = c; con_lines[con_n % 24][con_col] = 0; }
	}
	if (dirty && (!con_gfx || con_view)) con_draw();
}
/* Power + left soft + right soft toggles between the game picture and the boot console. */
static void con_toggle(void) {
	if (!con_view) {
		if (!framebuf) return;
		con_mem = malloc(lcd_w * lcd_h * 2 + 31);
		if (!con_mem) return;
		con_buf = (uint16_t*)(((intptr_t)con_mem + 31) & ~31);
		if (refresh_busy) { lcd_wait_any(); refresh_busy = 0; }
		sys_framebuffer(con_buf);
		con_view = 1; con_draw();
	} else {
		con_view = 0;
		if (refresh_busy) { lcd_wait_any(); refresh_busy = 0; }
		sys_framebuffer(framebuf);
		if (!(sys_data.mac & 0x100u)) { fp_lcd_flush(); fp_lcd_wait(); }
		else { sys_start_refresh(); sys_wait_refresh(); }
		free(con_mem); con_mem = NULL; con_buf = NULL;
	}
}

static void gfx_selftest(void) {
	unsigned x, y, frame, n = 0; uint32_t t0, t1;
	printf("LCD %ux%u, refresh %u.%03u Hz, limiter %u us, vsync %d\n", lcd_w, lcd_h,
		(unsigned)(refresh_milli / 1000), (unsigned)(refresh_milli % 1000), (unsigned)period_us, cfg.vsync);
	fflush(stdout);
	t0 = sys_timer_ms();
	for (frame = 0; sys_timer_ms() - t0 < 4000; frame++, n++) {
		for (y = 0; y < lcd_h; y++)
			for (x = 0; x < lcd_w; x++)
				framebuf[y * lcd_w + x] = ((x + frame * 3) & 32) ? 0xffe0 : (y < lcd_h / 2 ? 0x001f : 0xf800);
		gfx_present();
	}
	t1 = sys_timer_ms() - t0;
	printf("%u frames in %u ms = %u.%02u fps (render work included)\n", n, (unsigned)t1,
		(unsigned)(n * 1000 / t1), (unsigned)(n * 100000 / t1 % 100));
}

/* ------------------------------------------------------------ memory */
/* The phone's malloc() aborts when it runs out, so never probe with it.
 * Walk the allocator's free list instead (layout from libc/malloc.h). */
struct _mchunk_ { void *prev; intptr_t size; };
struct _mfree_ { struct _mfree_ *next, *prev; };
extern struct _mfree_ *_mfree0;
static size_t largest_block(void) {
	struct _mfree_ *f; intptr_t best = 0;
	for (f = _mfree0; f; f = f->next) {
		intptr_t sz = ((struct _mchunk_*)f)[-1].size;
		if (sz > best) best = sz;
	}
	best -= 256;  /* header/alignment slack */
	return best > 0 ? (size_t)best : 0;
}

int plat_can_alloc(size_t n) { return largest_block() >= n + 4096; }
uint32_t plat_largest_free_kb(void) { return (uint32_t)(largest_block() >> 10); }
extern int keypad_read_pb(void);
int plat_decline_pressed(void) { return keypad_read_pb() ? 1 : 0; }

static int has_rt(const char *p) {
	for (; *p; p++) if (!strncmp(p, "fpjvm_rt.jar", 12)) return 1;
	return 0;
}

extern const char *fs_dir, *fs_prefix;
extern int fs_83;
void fs_short83(const char *in, char *out);
#if LIBC_SDIO >= 3
int fat_mkdir(const char *name);
#endif

void fs_longname(const char *in, char *out);
#if LIBC_SDIO >= 3
int plat_mkdir(const char *path) { return fat_mkdir(path); }
/* Create data_dir and any missing parent folders (long names are fine). */
static void make_dirs(const char *path) {
	char tmp[100]; size_t l = strlen(path), i;
	if (l >= sizeof tmp) return;
	memcpy(tmp, path, l + 1);
	while (l > 1 && (tmp[l - 1] == '/' || tmp[l - 1] == '\\')) tmp[--l] = 0;
	for (i = 1; i <= l; i++) {
		if (tmp[i] == '/' || tmp[i] == '\\' || !tmp[i]) {
			char c = tmp[i]; tmp[i] = 0;
			if (i > 1) fat_mkdir(tmp);
			tmp[i] = c;
		}
	}
}

#endif

static int ends_with_ext_ci(const char *s, size_t n, const char *ext4) {
	if (n <= 4 || !s) return 0;
	const char *e = s + n - 4;
	return e[0] == '.' && (e[1] | 32) == ext4[1] && (e[2] | 32) == ext4[2] && (e[3] | 32) == ext4[3];
}

/* Pick the folder (or file-name prefix) where this game keeps its saved data. */
static void setup_data_dir(const char *jar) {
	static char dir[200], pre[72];
	char base[64], folder[72], old[16], probe[220]; const char *b = jar, *p; size_t n; FILE *f;
	size_t dl = strlen(cfg.data_dir);
	fs_dir = cfg.data_dir;
	fs_prefix = "";
#if LIBC_SDIO >= 3
	fs_83 = 1;   /* FAT card: long names for new data, 8.3 names of older versions still found */
	make_dirs(cfg.data_dir);
#endif
	fs_dir = cfg.data_dir;
	if (!jar || !cfg.data_folders || dl > 100) return;
	for (p = jar; *p; p++) if (*p == '/' || *p == '\\') b = p + 1;
	n = strlen(b);
	if (ends_with_ext_ci(b, n, ".jar")) n -= 4;
	if (n >= sizeof base) n = sizeof base - 1;
	memcpy(base, b, n); base[n] = 0;
	fs_short83(base, old);
	fs_longname(base, folder);
	snprintf(dir, sizeof dir, "%s%s", cfg.data_dir, folder);
#if LIBC_SDIO >= 3
	{ /* a folder made by an older version (8.3 name) keeps being used if the long one doesn't exist yet */
		char od[200]; snprintf(od, sizeof od, "%s%s/APP.TXT", cfg.data_dir, old);
		snprintf(probe, sizeof probe, "%s/APP.TXT", dir);
		if (strcmp(old, folder)) {
			FILE *t = fopen(probe, "rb");
			if (t) fclose(t);
			else if ((t = fopen(od, "rb"))) { fclose(t); snprintf(dir, sizeof dir, "%s%s", cfg.data_dir, old); }
		}
	}
	fat_mkdir(dir);
#endif
	strcat(dir, "/");
	snprintf(probe, sizeof probe, "%sAPP.TXT", dir);
	f = fopen(probe, "wb");
	if (f) {
		fwrite(jar, 1, strlen(jar), f);
		fclose(f);
		fs_dir = dir;
	} else {
		snprintf(pre, sizeof pre, "%s_", folder);
		fs_prefix = pre;
	}
}

#if WITH_JZPROBE
extern int jz_probe(const char *path);
#endif
static int fpjvm_main(int argc, char **argv) {
	const char *cfgpath = DEF_CFG, *cp = NULL, *jar = NULL, *midx = "1";
	int i = 1, selftest = 0, jzprobe = 0, drawtest = 0, benchrun = 0, benchkb = -1; const char *jad_given = NULL;
	size_t avail, meta, heap, reserve;
	char cname[300], cpbuf[300]; Class *mc; Method *mm; Class *sa; ref_t arr; int nargs;
	const char *ov_k[16], *ov_v[16]; int nov = 0;
	const char *mainargs[3]; int nmain = 0; static char propbuf[3600];
	char run_cp[256];

	for (; i < argc && argv[i][0] == '-'; i++) {
		if (!strcmp(argv[i], "--")) { i++; break; }
		else if (!strcmp(argv[i], "--gram-repin") || !strcmp(argv[i], "--gram-repin=1")) fpj_lcd_set_gram_repin(1);
		else if (!strcmp(argv[i], "--gram-repin=0")) fpj_lcd_set_gram_repin(0);
		else if (!strcmp(argv[i], "-cfg") && i + 1 < argc) cfgpath = argv[++i];
		else if (!strcmp(argv[i], "-cp") && i + 1 < argc) cp = argv[++i];
		else if (!strcmp(argv[i], "-jar") && i + 1 < argc) {
			jar = argv[++i];
			if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') midx = argv[++i];
		}
		else if (!strcmp(argv[i], "-bench")) { benchrun = 1; if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') benchkb = atoi(argv[++i]); }
		else if (!strcmp(argv[i], "-gfxtest")) selftest = 1;
		else if (!strcmp(argv[i], "-jzprobe")) jzprobe = 1;
		else if (!strcmp(argv[i], "-drawtest")) drawtest = 1;
		else if (i + 1 < argc && nov < 16) {   /* -name value: any config key, for this run only */
			const char *n = argv[i] + 1; if (*n == '-') n++;
			if (!strcmp(n, "midlet_res")) n = "midlet_resolution";
			else if (!strcmp(n, "mr")) n = "midlet_resolution";
			else if (!strcmp(n, "dd")) n = "draw_direction";
			else if (!strcmp(n, "lcd_res")) n = "lcd_resolution";
			else if (!strcmp(n, "fps")) n = "fps_limit";
			ov_k[nov] = n; ov_v[nov++] = argv[++i];
		}
		else { printf("unknown option %s\n", argv[i]); return 2; }
	}
	for (; i < argc; i++) {
		if (!strcmp(argv[i], "--gram-repin") || !strcmp(argv[i], "--gram-repin=1") || !strcmp(argv[i], "gram_repin=1")) fpj_lcd_set_gram_repin(1);
		else if (!strcmp(argv[i], "--gram-repin=0") || !strcmp(argv[i], "gram_repin=0")) fpj_lcd_set_gram_repin(0);
		else if (!strcmp(argv[i], "-jar") && i + 1 < argc) {
			jar = argv[++i];
			if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') midx = argv[++i];
		}
		else if (!strcmp(argv[i], "-cfg") && i + 1 < argc) cfgpath = argv[++i];
		else if (!strcmp(argv[i], "-cp") && i + 1 < argc) cp = argv[++i];
		else break;
	}
#if LIBC_SDIO >= 3
	if (!gfx_init()) return 1;          /* native size first, so every message is visible */
	fp_usb_init();                      /* Round 11: cold-boot USB enumeration (1782:4d00) */
	printf("fpj2me starting\n");
#endif
	cfg_load(cfgpath);
	for (int q = 0; q < nov; q++) { cfg_apply(ov_k[q], ov_v[q]); printf("option: %s = %s\n", ov_k[q], ov_v[q]); }
	vm_platform = cfg.platform;
	if (jar) {   /* a .jad given instead of the jar: use its MIDlet-Jar-URL (file name part), next to the .jad */
		size_t jl = strlen(jar);
		if (jl > 4 && (!strcmp(jar + jl - 4, ".jad") || !strcmp(jar + jl - 4, ".JAD"))) {
			FILE *jf = fopen(jar, "rb");
			static char jbuf[2049], jnew[200];
			if (jf) {
				size_t n = fread(jbuf, 1, 2048, jf); fclose(jf); jbuf[n] = 0;
				const char *u = NULL; for (const char *q = jbuf; *q; q++) if (!memcmp(q, "MIDlet-Jar-URL:", 15)) { u = q; break; }
				if (u) {
					u += 15; while (*u == ' ') u++;
					const char *e = u; while (*e && *e != '\r' && *e != '\n') e++;
					const char *b = e; while (b > u && b[-1] != '/') b--;
					size_t dl = jl; while (dl > 0 && jar[dl - 1] != '/' && jar[dl - 1] != '\\') dl--;
					if (dl + (size_t)(e - b) < sizeof jnew - 1) {
						memcpy(jnew, jar, dl); memcpy(jnew + dl, b, e - b); jnew[dl + (e - b)] = 0;
						jad_given = jar; jar = jnew;
						printf("JAD %s -> jar %s\n", jad_given, jar);
					}
				} else printf("no MIDlet-Jar-URL in %s\n", jar);
			} else printf("cannot open %s\n", jar);
		}
	}
	apply_direction();
	if (cfg.lcd_cmds[0]) lcd_send_cmds(cfg.lcd_cmds);
	swap_on = cfg.swap; set_str(swap_path, sizeof swap_path, cfg.swap_file); swap_cap = (uint32_t)cfg.swap_kb * 1024; swap_setup();
	if (cp) set_str(run_cp, sizeof run_cp, cp);
	else set_str(run_cp, sizeof run_cp, cfg.cp);
	if (!has_rt(run_cp)) {   /* old config files: always keep the runtime library */
		snprintf(cpbuf, sizeof cpbuf, "%s;%s", DEF_CP, run_cp);
		set_str(run_cp, sizeof run_cp, cpbuf);
	}
	if (jar) {
		snprintf(cpbuf, sizeof cpbuf, "%s;%s", run_cp, jar);
		set_str(run_cp, sizeof run_cp, cpbuf);
	}
	gfx_err_log = cfg.err_log; gfx_key_log = cfg.key_log;
	{ extern void diag_log_file(const char *line); extern void diag_key_log_start(const char *jar); char lb[320]; snprintf(lb, sizeof lb, "START jar=%s cp=%s", jar ? jar : "(none)", run_cp); diag_log_file(lb); diag_key_log_start(jar ? jar : "(none)"); }
	setup_data_dir(jar); gfx_fps_log = cfg.fps_log;

	if (jar || selftest || drawtest || LIBC_SDIO >= 3) {
		int w, h;
		if (LIBC_SDIO >= 3) {
			gfx_pace();
			if ((strcmp(cfg.lcd_res, "auto") && parse_res(cfg.lcd_res, &w, &h) && ((unsigned)w != lcd_w || (unsigned)h != lcd_h))) {
				if (!gfx_init()) { printf("no memory for framebuffer\n"); return 1; }
			}
		} else if (!gfx_init()) { printf("no memory for framebuffer\n"); return 1; }
	}
	if (cfg_missing) cfg_create(cfgpath);
	if (benchrun) {
#if WITH_BENCH
		extern void fp_bench(int); fp_bench(benchkb >= 0 ? benchkb : cfg.swap_kb); return 0;
#else
		(void)benchkb;
		printf("bench disabled (rebuild with WITH_BENCH=1)\n"); return 1;
#endif
	}
	if (selftest) { gfx_selftest(); return 0; }
	if (drawtest) {
#if WITH_DRAWTEST
		draw_test(); return 0;
#else
		printf("drawtest disabled (rebuild with WITH_DRAWTEST=1)\n"); return 1;
#endif
	}
	if (jzprobe) {
#if WITH_JZPROBE
		int jr = jz_probe(DEF_DATA "jzprobe.txt");
#if LIBC_SDIO >= 3
		wait_key_sd();
#endif
		return jr;
#else
		printf("jzprobe disabled (rebuild with WITH_JZPROBE=1)\n"); return 1;
#endif
	}
	if (jar) {
		int w, h;
		gfx_midlet_w = (gfx_soft_rot & 1) ? lcd_h : lcd_w; gfx_midlet_h = (gfx_soft_rot & 1) ? lcd_w : lcd_h;
		{ extern int gfx_lcd_w, gfx_lcd_h; gfx_lcd_w = gfx_midlet_w; gfx_lcd_h = gfx_midlet_h; }
		if (strcmp(cfg.midlet_res, "auto") && parse_res(cfg.midlet_res, &w, &h)) { gfx_midlet_w = w; gfx_midlet_h = h; }
		gfx_scale_mode = !strcmp(cfg.scale, "none") ? 0 : !strcmp(cfg.scale, "integer") ? 2 : !strcmp(cfg.scale, "stretch") ? 3 : 1;
		mainargs[nmain++] = midx;
		{ /* properties: <game>.jad next to the jar, then app_properties from the config */
			size_t jl = strlen(jar), pl = 0; char jp[200];
			if (jad_given) { FILE *jf = fopen(jad_given, "rb"); if (jf) { pl = fread(propbuf, 1, 3000, jf); fclose(jf); printf("JAD: %s (%u bytes)\n", jad_given, (unsigned)pl); } }
			else if (jl < sizeof jp - 1 && ends_with_ext_ci(jar, jl, ".jar")) {
				for (int t = 0; t < 2; t++) {
					memcpy(jp, jar, jl - 3); memcpy(jp + jl - 3, t ? "JAD" : "jad", 4);
					FILE *jf = fopen(jp, "rb");
					if (jf) { pl = fread(propbuf, 1, 3000, jf); fclose(jf); printf("JAD: %s (%u bytes)\n", jp, (unsigned)pl); break; }
				}
			}
			propbuf[pl++] = '\n';
			for (const char *q = cfg.app_props; *q && pl < sizeof propbuf - 2; q++) propbuf[pl++] = *q == ';' ? '\n' : *q;
			propbuf[pl] = 0;
			if (pl > 1) mainargs[nmain++] = propbuf;
		}
	}

	if (cfg.reserve_kb < 0 || cfg.tstack_kb < 0 || cfg.meta_kb < 0 || cfg.heap_kb < 0) {
		printf("invalid negative memory setting in cfg\n"); return 1;
	}
	reserve = (size_t)cfg.reserve_kb * 1024;
	avail = largest_block();
	printf("RAM: largest free block %u KB\n", (unsigned)(avail >> 10)); fflush(stdout);
	if (avail < reserve + (256u << 10)) { printf("not enough memory\n"); return 1; }
	avail -= reserve;
	vm.classpath = run_cp;
	res_init(run_cp);
	vm.thread_stack_words = cfg.tstack_kb ? cfg.tstack_kb * 256 : (avail > (4u << 20) ? 4096 : 1024);
	if (cfg.meta_kb) meta = (size_t)cfg.meta_kb << 10;
	else {
		/* metadata = what the VM itself needs (GC bitmaps, mark and VM stacks, a few thread stacks) + room for the classes in the jars:
		   about 1.7x the game's class bytes, and half of the runtime library's (only part of it gets loaded); capped with a heap floor. */
		uint32_t cb_rt, cb_app; res_class_bytes(&cb_rt, &cb_app);
		size_t bm = (((avail >> 3) + 31) / 32) * 4 * 2;
		meta = bm + 8192 * 4 + 16 * 1024 * 4 + (size_t)vm.thread_stack_words * 4 * 6 + (size_t)cb_app / 10 * 17 + cb_rt / 2 + (32u << 10);
		if (meta < (256u << 10)) meta = 256u << 10;
		if (avail > (512u << 10) && meta > avail - (256u << 10)) meta = avail - (256u << 10);
		printf("metadata sized from the jars: app classes %u KB, runtime classes %u KB\n", (unsigned)(cb_app >> 10), (unsigned)(cb_rt >> 10));
	}
	if (cfg.heap_kb) heap = (size_t)cfg.heap_kb << 10;
	else {
		size_t slack = 64u << 10;
		if (meta >= avail || avail - meta <= slack) { printf("heap_kb/meta_kb too large (max %u KB)\n", (unsigned)(avail >> 10)); return 1; }
		heap = avail - meta - slack;
	}
	if (meta > avail || heap > avail - meta) { printf("heap_kb/meta_kb too large (max %u KB)\n", (unsigned)(avail >> 10)); return 1; }
	printf("heap %u KB, metadata %u KB\n", (unsigned)(heap >> 10), (unsigned)(meta >> 10)); fflush(stdout);

	mem_init(meta, heap, 16 * 1024);
	natives_init();
	if (strcmp(cfg.jazelle, "off")) {
		int jzm = !strcmp(cfg.jazelle, "loops") ? 1 : 2;
		printf("Jazelle hardware: %s (%s)\n", jz_init(jzm) ? "on" : "not available", jzm == 2 ? "full" : "loops only");
		if (cfg.jz_excl[0]) { jz_exclude(cfg.jz_excl); printf("Jazelle excluded opcodes: %s\n", cfg.jz_excl); }
	}
	else printf("Jazelle hardware: off\n");
	if (jar) snprintf(cname, sizeof cname, "javax/microedition/midlet/Launcher");
	else {
		if (i >= argc) { printf("usage: fpjvm [-cfg file] [-cp dirs] [-jar game.jar [n]] [-gfxtest] [MainClass args]\n"); return 2; }
		snprintf(cname, sizeof cname, "%s", argv[i]);
	}
	for (char *p = cname; *p; p++) if (*p == '.') *p = '/';
	mc = class_load(cname);
	if (!mc) { printf("Error: cannot load class %s (classpath %s)\n", cname, cfg.cp); return 1; }
	mm = class_find_method(mc, "main", "([Ljava/lang/String;)V");
	if (!mm) { printf("Error: no main method in %s\n", cname); return 1; }
	nargs = jar ? nmain : argc - i - 1;
	sa = class_array_by_name("[Ljava/lang/String;");
	arr = heap_alloc(sa, nargs);
	root_push(&arr);
	for (int k = 0; k < nargs; k++) { ref_t s = str_new_utf8(jar ? mainargs[k] : argv[i + 1 + k]); OW(arr)[2 + k] = s; }
	root_pop(1);
	i = vm_run_main(mc, mm, arr);
	fflush(stdout);
	return i;
}

#if LIBC_SDIO >= 3
static void wait_key_sd(void) {
	uint32_t t0 = sys_timer_ms(); int key;
	printf("(press any key)\n"); fflush(stdout);
	while (sys_event(&key) != EVENT_END);
	while (sys_timer_ms() - t0 < 60000) {
		int t = sys_event(&key);
		if (t == EVENT_KEYDOWN) break;
		if (t == EVENT_END) sys_wait_ms(20);
	}
}
#else
static void wait_key_sd(void) {}
#endif

#if defined(DIAG) && DIAG
/* Boot diagnostics: DIAG=1 paints the screen red, DIAG=2 also tests the SD card files. */
static void diag_fill(uint16_t c) {
	unsigned i, n = lcd_w * lcd_h;
	for (i = 0; i < n; i++) framebuf[i] = c;
	sys_start_refresh(); sys_wait_refresh();
}
int main(int argc, char **argv) {
	struct sys_display *d = &sys_data.display;
	uint32_t t0; FILE *f; (void)argc; (void)argv;
	lcd_w = d->w2 = d->w1; lcd_h = d->h2 = d->h1;
	framebuf_mem = malloc(lcd_w * lcd_h * 2 + 31);
	framebuf = (uint16_t*)(((intptr_t)framebuf_mem + 31) & ~31);
	sys_framebuffer(framebuf);
	sys_start();
	diag_fill(0xf800);                       /* red: program started, display works */
	t0 = sys_timer_ms(); while (sys_timer_ms() - t0 < 1500) sys_wait_ms(10);
#if DIAG >= 2
	f = fopen("/fpbin/config.txt", "rb");
	diag_fill(f ? 0x07e0 : 0x001f);          /* green: config.txt opened, blue: not found */
	if (f) fclose(f);
	t0 = sys_timer_ms(); while (sys_timer_ms() - t0 < 1500) sys_wait_ms(10);
	f = fopen("/fpbin/fpjvm_rt.jar", "rb");
	diag_fill(f ? 0x07e0 : 0x001f);          /* same for the runtime jar */
	if (f) fclose(f);
	t0 = sys_timer_ms(); while (sys_timer_ms() - t0 < 1500) sys_wait_ms(10);
	f = fopen("/games/j2me/asphalt6.jar", "rb");
	diag_fill(f ? 0x07e0 : 0x001f);          /* and the game */
	if (f) fclose(f);
	t0 = sys_timer_ms(); while (sys_timer_ms() - t0 < 1500) sys_wait_ms(10);
	f = fopen("/fpbin/fpjvm.cfg", "wb");
	diag_fill(f ? 0xffe0 : 0xf81f);          /* yellow: can create files, magenta: cannot */
	if (f) { fwrite("test\n", 1, 5, f); fclose(f); }
	t0 = sys_timer_ms(); while (sys_timer_ms() - t0 < 1500) sys_wait_ms(10);
#endif
	diag_fill(0xffff);                       /* white: finished */
	t0 = sys_timer_ms(); while (sys_timer_ms() - t0 < 1500) sys_wait_ms(10);
	return 0;
}
#else
static void vm_reset_all(void) {
	if (con_view) con_toggle();
	if (refresh_busy) { lcd_wait_any(); refresh_busy = 0; }
	jz_shutdown();
	m3g_reset();
	gfx_swap_reset();
	fp_usb_reset();
	natives_reset();
	thread_reset();
	interp_reset();
	loader_reset();
	res_reset();
	mem_reset();
	cfg = default_cfg_vals;
	vm_platform = cfg.platform;
	cfg_missing = 0;
	key_turn = 0;
	m3g_res_div = 0; m3g_skip_tiny = 0; m3g_affine = 0; m3d_all_float = 0;
	fs_dir = DEF_DATA; fs_prefix = "";
	swap_on = 0; swap_cap = 0;
	period_us = 0; deadline_us = 0;
	con_n = 0; con_col = 0; con_lines[0][0] = 0; con_gfx = 0;
	pf_idle_ms = 0; pf_idle_n = 0;
	memset(pf_yh_n, 0, sizeof pf_yh_n);
	memset(pf_yh_ms, 0, sizeof pf_yh_ms);
	memset(pf_idle_tid_ms, 0, sizeof pf_idle_tid_ms);
	pf_wake_tid = 0;
}

static void banner_msg(uint16_t c, const char *l1, const char *l2) {
	fp_fill_rect(0, 0, fp_menu_w, fp_menu_h, c);
	if (l1) fp_draw_text(2, 4 * FP_FONT_H, l1, 0xFFFF);
	if (l2) fp_draw_text(2, 6 * FP_FONT_H, l2, 0xFFFF);
	fp_lcd_flush();
	fp_lcd_wait();
}

int main(int argc, char **argv) {
	int rc;
#if LIBC_SDIO >= 3
	/* If no -jar or positional MainClass was passed, open the built-in JAR picker */
	int has_target = 0;
	for (int k = 1; k < argc; k++) {
		if (!strcmp(argv[k], "-jar") || !strcmp(argv[k], "-gfxtest") ||
		    !strcmp(argv[k], "-jzprobe") || !strcmp(argv[k], "-drawtest") ||
		    !strcmp(argv[k], "-bench")) { has_target = 1; break; }
		if (argv[k][0] != '-' && strcmp(argv[k], "gram_repin=0") && strcmp(argv[k], "gram_repin=1")) {
			/* ignore flag values */
			if (k > 1 && argv[k - 1][0] == '-' && strcmp(argv[k - 1], "--") &&
			    strcmp(argv[k - 1], "--gram-repin") && strcmp(argv[k - 1], "--gram-repin=0") &&
			    strcmp(argv[k - 1], "--gram-repin=1")) continue;
			has_target = 1; break;
		}
	}
	if (!has_target) {
		for (int k = 1; k < argc; k++) {
			if (!strcmp(argv[k], "--gram-repin") || !strcmp(argv[k], "--gram-repin=1") || !strcmp(argv[k], "gram_repin=1"))
				fpj_lcd_set_gram_repin(1);
			else if (!strcmp(argv[k], "--gram-repin=0") || !strcmp(argv[k], "gram_repin=0"))
				fpj_lcd_set_gram_repin(0);
		}
		if (!gfx_init()) return 1;
		banner_msg(0x001F, "fpj2me", "scanning...");
		{ int key; while (sys_event(&key) != EVENT_END); }
		fp_usb_init();
		for (;;) {
			char jar[48];
			if (fp_menu_run(jar, sizeof jar) == 0) break;
			banner_msg(0x07E0, "loading", jar);
			{ int key, lim = 64; while (lim-- > 0 && sys_event(&key) != EVENT_END); }
			char *jargv[4] = { argv[0], "-jar", jar, NULL };
			in_menu_mode = 1;
			fatal_shown = 0;
			con_gfx = 0;
			if (fpj_setjmp(menu_jmp) == 0) {
				menu_exit_code = fpjvm_main(3, jargv);
			}
			in_menu_mode = 0;
			if (menu_exit_code && !fatal_shown) {
				if (con_n > 0) { con_gfx = 0; con_draw(); }
				else banner_msg(0xF800, "exit error", jar);
				wait_key_sd();
			}
			vm_reset_all();
			{ int key, lim = 64; while (lim-- > 0 && sys_event(&key) != EVENT_END); }
		}
		exit(0);
		return 0;
	}
#endif
	rc = fpjvm_main(argc, argv);
	if (rc) wait_key_sd();
	return rc;
}
#endif
