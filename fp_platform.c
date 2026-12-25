/*
 * fpj2me unified — fp_platform.c : stage-1 & stage-2 hardware glue.
 *
 * Combines:
 *   - amorphousneon/fpj2me: 128x160 native portrait panel switch,
 *     raw LCDC EOF wait gate, opt-in --gram-repin, keypad rotation
 *     clear, cold-boot SC6531E USB enumeration (1782:4d00), raw bulk
 *     USB transport + idle EP0 pump, fp_menu.c HAL bridge.
 *   - NevilEsrock/fpj2me: dynamic panel sizing fallback (240x320 etc.),
 *     Power+key bit-15 preserved in keytrn[1], app-side sys_lcd_write()
 *     (replaces -DFPJVM_HOOKS in fpdoom/syscode.c), app-side fat_mkdir()
 *     (replaces the edit in fpdoom/fatfile.c).
 *
 * Upstream fpdoom remains 100% unmodified.
 */
#include <stdint.h>
#include <string.h>
#include "syscode.h"
#include "platform.h"
#include "fpj_lcd.h"
#include "fpj_key.h"

#ifdef LIBC_SDIO
#if LIBC_SDIO >= 3
#include "fatfile.h"
#if FAT_WRITE
int fat_move_entry(fatdata_t *fatdata, const char *src, unsigned dstdir, const char *newname);
#endif
_Static_assert(sizeof(fat_entry_t) == 32, "fat_entry_t ABI mismatch with upstream fpdoom");
_Static_assert(sizeof(fatdata_t) == 52, "fatdata_t ABI mismatch with upstream fpdoom (ARMv5TE)");
_Static_assert(__builtin_offsetof(fatdata_t, csize) == 48, "fatdata_t.csize offset mismatch");
_Static_assert(__builtin_offsetof(fatdata_t, flags) == 50, "fatdata_t.flags offset mismatch");
#endif
#endif

/* Active framebuffer pointer shared with fp_font.c / fp_menu.c */
uint16_t *fp_menu_fb;
int fp_menu_w = FP_LCD_W, fp_menu_h = FP_LCD_H;

/* ------------------------------------------------------------------ *
 * LCD: SC6531E parallel-DBI (LCM) & SPI primitives
 * ------------------------------------------------------------------ */
static FpjLcdPlan fpj_plan;
static unsigned fpj_frame_armed;
static int fpj_gram_repin;

#define FPJ_LCM_REG_BASE 0x20800000u
#define FPJ_LCM_CR(x)    (*(volatile uint32_t *)(FPJ_LCM_REG_BASE + (x)))
#define FPJ_LCM_FIFO(cs, idx) \
    (*(volatile uint16_t *)(((uint32_t)(cs) << 26) | 0x60000000u | ((uint32_t)(idx) << 17)))
#define FPJ_RETIRE_MS    150u

static void fpj_lcm_set_mode(unsigned val)
{
    uint32_t cs = sys_data.lcd_cs;
    uint32_t t0 = sys_timer_ms();
    while (FPJ_LCM_CR(0) & 2u) {
        if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS) break;
    }
    FPJ_LCM_CR(0x10 + (cs << 4)) = val;
}

static void fpj_lcm_send(unsigned idx, unsigned val)
{
    uint32_t t0 = sys_timer_ms();
    while (FPJ_LCM_CR(0) & 2u) {
        if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS) break;
    }
    FPJ_LCM_FIFO(sys_data.lcd_cs, idx) = (uint16_t)val;
}

typedef volatile struct {
    uint32_t txd, clkd, ctl0, ctl1;
    uint32_t ctl2, ctl3, ctl4, ctl5;
    uint32_t int_en, int_clr, int_raw, int_mask;
    uint32_t sts1, sts2, dspwait, sts3;
    uint32_t ctl6, sts4, fifo_rst, ctl7;
    uint32_t sts5, ctl8, ctl9, ctl10;
    uint32_t ctl11, ctl12, sts6, sts7;
    uint32_t sts8, sts9;
} fpj_spi_t;

#define FPJ_TX_END_IRQ    (1u << 8)
#define FPJ_RETIRE_MS     150u
#define FPJ_LCDC_EOF_BIT  (1u << 0)
#define FPJ_LCDC_WAIT_MS  50u
#define FPJ_SPI_HLD_EN    (1u << 7)
#define FPJ_SPI_RGB565_EN (1u << 14)

static void fpj_spi_wait_idle(fpj_spi_t *spi)
{
    uint32_t t0 = sys_timer_ms();
    while (!(spi->sts2 & (1u << 7))) {
        if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS) break;
    }
    while (spi->sts2 & (1u << 8)) {
        if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS) break;
    }
}

static void fpj_spi_retire_frame(fpj_spi_t *spi)
{
    uint32_t t0 = sys_timer_ms();
    while (!(spi->int_raw & FPJ_TX_END_IRQ)) {
        if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS)
            break;
    }
    while (!(spi->sts2 & (1u << 7))) {
        if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS) break;
    }
    while (spi->sts2 & (1u << 8)) {
        if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS) break;
    }
    spi->int_clr |= FPJ_TX_END_IRQ;
}

static void fpj_spi_send8(fpj_spi_t *spi, unsigned cd, unsigned data)
{
    uint32_t t0;
    unsigned chnl = spi->ctl0 & (0x1fu << 2);
    spi->ctl0 = (spi->ctl0 & ~(0x1fu << 2)) | (8u << 2);
    if (!cd) spi->ctl8 &= ~(1u << 15);
    spi->ctl8 &= ~0x3ffu;
    spi->ctl9 = (spi->ctl9 & ~0xffffu) | 1u;
    spi->int_clr |= FPJ_TX_END_IRQ;
    spi->ctl12 |= 2u;
    spi->txd = data;
    t0 = sys_timer_ms();
    while (!(spi->int_raw & FPJ_TX_END_IRQ)) {
        if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS) break;
    }
    spi->int_clr |= FPJ_TX_END_IRQ;
    while (spi->sts2 & (1u << 8)) {
        if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS) break;
    }
    while (!(spi->sts2 & (1u << 7))) {
        if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS) break;
    }
    spi->ctl0 = (spi->ctl0 & ~(0x1fu << 2)) | chnl;
    if (!cd) spi->ctl8 |= (1u << 15);
}

static void fpj_lcd_cmd(unsigned cmd, const uint8_t *args, int n)
{
    int i;
    if (sys_data.spi) {
        fpj_spi_t *spi = (fpj_spi_t *)sys_data.spi;
        unsigned ctl7;
        fpj_spi_wait_idle(spi);
        ctl7 = spi->ctl7;
        spi->ctl7 = ctl7 & ~(FPJ_SPI_HLD_EN | FPJ_SPI_RGB565_EN);
        fpj_spi_send8(spi, 0, cmd);
        for (i = 0; i < n; i++) fpj_spi_send8(spi, 1, args[i]);
        spi->ctl7 = ctl7;
    } else {
        uint32_t t0 = sys_timer_ms();
        while (FPJ_LCM_CR(0) & 2u) {
            if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS) break;
        }
        fpj_lcm_set_mode(1);
        fpj_lcm_send(0, cmd);
        for (i = 0; i < n; i++) fpj_lcm_send(1, args[i]);
        fpj_lcm_set_mode(0x28);
    }
}

static void fpj_lcd_bus_idle(void)
{
    if (sys_data.spi) {
        fpj_spi_t *spi = (fpj_spi_t *)sys_data.spi;
        fpj_spi_wait_idle(spi);
        spi->int_clr |= FPJ_TX_END_IRQ;
    } else {
        uint32_t t0 = sys_timer_ms();
        while (FPJ_LCM_CR(0) & 2u) {
            if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS) break;
        }
    }
}

/* App-side replacement for Nevil's -DFPJVM_HOOKS sys_lcd_write() */
void sys_lcd_write(int cmd, const uint8_t *d, unsigned n)
{
    if (sys_data.mac & FPJ_MAC_MONO) return;
    if (n > 32) n = 32;
    fpj_lcdc_wait_frame();
    if (sys_data.spi) fpj_spi_retire_frame((fpj_spi_t *)sys_data.spi);
    fpj_lcd_cmd((unsigned)cmd, d, (int)n);
}

void fpj_lcdc_wait_frame(void)
{
    uint32_t t0;
    if (!fpj_frame_armed) return;
    fpj_frame_armed = 0;
    t0 = sys_timer_ms();
    while (!(LCDC_BASE->irq.raw & FPJ_LCDC_EOF_BIT)) {
        if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_LCDC_WAIT_MS)
            break;
    }
    LCDC_BASE->irq.clr |= FPJ_LCDC_EOF_BIT;
}

static int fpj_plan_active(void)
{
    if (fpj_plan.reprogram) return 1;
    /* TWO_STAGE=1 builds compile fp_platform.c separately into part1 and part2.
     * lcd_appinit() writes part1's fpj_plan and updates shared sys_data; derive
     * portrait mode from sys_data so part2 never falls back to unbounded
     * sys_wait_refresh() or drops --gram-repin. */
    return !(sys_data.mac & FPJ_MAC_MONO) &&
           sys_data.display.w1 == (uint16_t)FP_LCD_W &&
           sys_data.display.h1 == (uint16_t)FP_LCD_H;
}

void fpj_lcd_set_gram_repin(int on) { fpj_gram_repin = on ? 1 : 0; }
int  fpj_lcd_is_portrait(void)      { return fpj_plan_active(); }

int fpj_lcd_apply_portrait(void)
{
    FpjLcdPlan *p = &fpj_plan;
    struct sys_display *d = &sys_data.display;
    uint8_t c4[4], r4[4], m1;
    int i;

    memset(p, 0, sizeof *p);
    p->mac    = sys_data.mac;
    p->rotate = sys_data.rotate;
    p->w1     = d->w1;
    p->h1     = d->h1;
    p->xoff   = FPJ_LCD_GRAM_XOFF;
    p->yoff   = FPJ_LCD_GRAM_YOFF;
    if (!fpj_lcd_plan(p)) return 0;

    fpj_lcd_bus_idle();
    m1 = (uint8_t)p->madctl;
    for (i = 0; i < 4; i++) { c4[i] = (uint8_t)p->caset[i]; r4[i] = (uint8_t)p->raset[i]; }
    fpj_lcd_cmd(0x36, &m1, 1);
    fpj_lcd_cmd(0x2A, c4, 4);
    fpj_lcd_cmd(0x2B, r4, 4);
    fpj_lcd_cmd(0x2C, (const uint8_t *)0, 0);

    sys_data.mac = (uint16_t)p->madctl;
    d->w1 = (uint16_t)p->pw;
    d->h1 = (uint16_t)p->ph;
    d->w2 = (uint16_t)p->fw;
    d->h2 = (uint16_t)p->fh;
    return 1;
}

void fpj_lcd_gram_reset(void)
{
    uint8_t c4[4], r4[4];
    int i;
    if (!fpj_plan_active()) return;
    if (sys_data.mac & FPJ_MAC_MONO) return;
    if (!fpj_gram_repin) return;

    fpj_lcdc_wait_frame();
    if (sys_data.spi) {
        fpj_spi_retire_frame((fpj_spi_t *)sys_data.spi);
    } else {
        uint32_t t0 = sys_timer_ms();
        while (FPJ_LCM_CR(0) & 2u) {
            if ((uint32_t)(sys_timer_ms() - t0) >= FPJ_RETIRE_MS) break;
        }
    }
    if (fpj_plan.reprogram) {
        for (i = 0; i < 4; i++) { c4[i] = (uint8_t)fpj_plan.caset[i]; r4[i] = (uint8_t)fpj_plan.raset[i]; }
    } else {
        unsigned x0 = FPJ_LCD_GRAM_XOFF, x1 = x0 + (unsigned)FP_LCD_W - 1;
        unsigned y0 = FPJ_LCD_GRAM_YOFF, y1 = y0 + (unsigned)FP_LCD_H - 1;
        c4[0] = (uint8_t)(x0 >> 8); c4[1] = (uint8_t)x0;
        c4[2] = (uint8_t)(x1 >> 8); c4[3] = (uint8_t)x1;
        r4[0] = (uint8_t)(y0 >> 8); r4[1] = (uint8_t)y0;
        r4[2] = (uint8_t)(y1 >> 8); r4[3] = (uint8_t)y1;
    }
    fpj_lcd_cmd(0x2A, c4, 4);
    fpj_lcd_cmd(0x2B, r4, 4);
    fpj_lcd_cmd(0x2C, (const uint8_t *)0, 0);
}

void fp_lcd_flush(void)
{
    fpj_lcdc_wait_frame();
    fpj_lcd_gram_reset();
    sys_start_refresh();
    if (!(sys_data.mac & FPJ_MAC_MONO)) fpj_frame_armed = 1;
}

void fp_lcd_wait(void) { fpj_lcdc_wait_frame(); }

uint32_t fp_time_ms(void) { return sys_timer_ms(); }

void fp_sleep_ms(uint32_t ms)
{
    fpj_usb_pump();
    sys_wait_ms(ms);
}

/* ------------------------------------------------------------------ *
 * Stage-1 hooks (replaces Nevil's hooks.c)
 * ------------------------------------------------------------------ */
void lcd_appinit(void)
{
    if (fpj_lcd_apply_portrait())
        return;
    struct sys_display *d = &sys_data.display;
    d->w2 = d->w1;
    d->h2 = d->h1;
}

void keytrn_init(void)
{
    uint8_t keymap[64];
    int i;
    /* Clear keypad rotation bits ONLY if 128x160 portrait switch applied */
    sys_data.rotate = (uint8_t)fpj_key_rotate(sys_data.rotate, fpj_plan.reprogram);
    sys_getkeymap(keymap);
    for (i = 0; i < 64; i++) {
        sys_data.keytrn[0][i] = keymap[i];
        sys_data.keytrn[1][i] = keymap[i] ? ((uint8_t)keymap[i] | (1u << 15)) : 0;
    }
}

/* Translate fpdoom raw key codes (used by Nevil's plat_key_poll) to KP_* for fp_menu.c */
static fp_key_t raw_to_kp(int raw)
{
    static const FpjRawKey rawmap[] = FPJ_RAWMAP;
    unsigned i;
    raw &= 0x7fff;
    for (i = 0; i < sizeof rawmap / sizeof rawmap[0]; i++)
        if ((int)rawmap[i].raw == raw) return rawmap[i].kp;
    return KP_NONE;
}

int fp_key_event(fp_key_t *key, int *pressed)
{
    int k;
    for (;;) {
        int ev = sys_event(&k);
        if (ev == EVENT_KEYDOWN || ev == EVENT_KEYUP) {
            fp_key_t kp = raw_to_kp(k);
            if (kp == KP_NONE) continue;
            *key = kp;
            *pressed = (ev == EVENT_KEYDOWN);
            return 1;
        }
        return 0;
    }
}

/* ------------------------------------------------------------------ *
 * App-side fat_mkdir() (replaces Nevil's edit to fpdoom/fatfile.c)
 * ------------------------------------------------------------------ */
#if defined(LIBC_SDIO) && LIBC_SDIO >= 3
int fat_mkdir(const char *name)
{
    fatdata_t *fatdata = &fatdata_glob;
    fat_entry_t *p = fat_find_path(fatdata, name);
    if (p) return (p->entry.attr & FAT_ATTR_DIR) != 0;
#if FAT_WRITE
    if (!fatdata->lastname) return 0;
    return fat_make_dir(fatdata, fatdata->lastdir, fatdata->lastname) != FAT_CLUST_ERR;
#else
    return 0;
#endif
}

int plat_file_remove(const char *path)
{
#if FAT_WRITE
    fatdata_t *fatdata = &fatdata_glob;
    fat_entry_t *p = fat_find_path(fatdata, path);
    if (!p || (p->entry.attr & FAT_ATTR_DIR)) return -1;
    fat_delete_entry(fatdata, p);
    fat_flush_buf1(fatdata);
    fat_flush_buf2(fatdata);
    return 0;
#else
    (void)path;
    return -1;
#endif
}

int plat_file_rename(const char *oldpath, const char *newpath)
{
#if FAT_WRITE
    fatdata_t *fatdata = &fatdata_glob;
    char dir[128];
    const char *slash = NULL, *p;
    const char *base;
    unsigned dstdir;
    if (!oldpath || !newpath || !oldpath[0] || !newpath[0]) return -1;
    for (p = newpath; *p; p++)
        if (*p == '/' || *p == '\\') slash = p;
    base = slash ? slash + 1 : newpath;
    if (!base[0]) return -1;
    if (!slash) {
        dir[0] = '.'; dir[1] = 0;
    } else if (slash == newpath) {
        dir[0] = '/'; dir[1] = 0;
    } else {
        size_t dl = (size_t)(slash - newpath);
        if (dl >= sizeof dir) return -1;
        memcpy(dir, newpath, dl);
        dir[dl] = 0;
    }
    dstdir = fat_dir_clust(fatdata, dir);
    if (!dstdir) return -1;
    return fat_move_entry(fatdata, oldpath, dstdir, base);
#else
    (void)oldpath; (void)newpath;
    return -1;
#endif
}
#endif

/* ------------------------------------------------------------------ *
 * USB cast transport + Round 11 cold-boot SC6531E UDC init (1782:4d00)
 * ------------------------------------------------------------------ */
#include "usbio.h"

#define FPJ_USB_BUFSIZE 0x800
typedef struct { uint32_t rpos, wpos; uint8_t buf[FPJ_USB_BUFSIZE + 64]; } fpj_usb_buf_t;
extern fpj_usb_buf_t usb_buf;

#define FPJ_AHB_USB_PWR   0x20501080u
#define FPJ_GR_USB_CTRL   0x8B000220u
#define FPJ_USB_CTRL_REG  0x90000000u
#define FPJ_ADI_LDO_USB   0x8200147Cu

static int fpj_usb_up;
#define FPJ_USB_PEEK_SZ 64u
static uint8_t fpj_usb_pbuf[FPJ_USB_PEEK_SZ];
static unsigned fpj_usb_pr, fpj_usb_pw, fpj_usb_pcnt;

extern int _chip;

int fp_usb_init(void)
{
    if (fpj_usb_up) return 0;

    if (_chip == 1) {
        MEM4(FPJ_AHB_USB_PWR) = 1u << 4;
        MEM4(FPJ_GR_USB_CTRL) = MEM4(FPJ_GR_USB_CTRL) | (1u << 5);
        sys_wait_ms(300);

        if (!(MEM4(FPJ_USB_CTRL_REG) & 1u)) {
            adi_write(FPJ_ADI_LDO_USB, adi_read(FPJ_ADI_LDO_USB) | 1u);
            MEM4(FPJ_USB_CTRL_REG) = MEM4(FPJ_USB_CTRL_REG) | (1u << 1);
            MEM4(FPJ_USB_CTRL_REG) = MEM4(FPJ_USB_CTRL_REG) | 1u;
            usb_init();
            adi_write(FPJ_ADI_LDO_USB, adi_read(FPJ_ADI_LDO_USB) & ~1u);
        } else {
            usb_init();
        }
    } else {
        usb_init();
    }

    fpj_usb_up = 1;
    return 0;
}

int fp_usb_read(void *dst, unsigned len)
{
    uint8_t *d = (uint8_t *)dst;
    int got = 0;
    if (!len) return 0;
    while (fpj_usb_pcnt && len) {
        *d++ = fpj_usb_pbuf[fpj_usb_pr];
        fpj_usb_pr = (fpj_usb_pr + 1u) & (FPJ_USB_PEEK_SZ - 1u);
        fpj_usb_pcnt--;
        got++;
        len--;
    }
    if (!len) return got;
    return got + usb_read(d, len, USB_NOWAIT);
}

int fp_usb_write(const void *src, unsigned len)
{
    if (!len) return 0;
    /* Upstream fpdoom/usbio.c:usb_write() sends every byte synchronously but
     * omits `s += len;` on the final chunk (<= 64 B), so it returns 0 for
     * 1-byte ACKs ('R', 'K', 'Q') and short writes. */
    (void)usb_write(src, len);
    return (int)len;
}

unsigned fp_usb_available(void)
{
    return (unsigned)((usb_buf.wpos - usb_buf.rpos) & (FPJ_USB_BUFSIZE - 1))
         + fpj_usb_pcnt;
}

void fp_usb_reset(void)
{
    fpj_usb_pr = 0;
    fpj_usb_pw = 0;
    fpj_usb_pcnt = 0;
    usb_buf.rpos = 0;
    usb_buf.wpos = 0;
}

void fpj_usb_pump(void)
{
    uint8_t t;
    if (!fpj_usb_up) return;
    /* Drain 1 byte into the small peek ring when space allows so upstream
     * usb_read() keeps invoking its static usb_check_int() (EP0 handler)
     * even when unread bulk data sits in usb_buf. */
    if (fpj_usb_pcnt < FPJ_USB_PEEK_SZ &&
        usb_read(&t, 1, USB_NOWAIT) == 1) {
        fpj_usb_pbuf[fpj_usb_pw] = t;
        fpj_usb_pw = (fpj_usb_pw + 1u) & (FPJ_USB_PEEK_SZ - 1u);
        fpj_usb_pcnt++;
    }
}
