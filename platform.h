/*
 * fpj2me unified — platform.h : HAL contract for menu/font/LCD/USB helpers.
 * Keeps upstream fpdoom 100% unmodified.
 */
#ifndef FPJ2ME_PLATFORM_H
#define FPJ2ME_PLATFORM_H

#include <stdint.h>
#include <stddef.h>

#ifndef FP_LCD_W
#define FP_LCD_W 128
#define FP_LCD_H 160
#endif

/* Active RGB565 framebuffer (may be 128x160, 240x320, etc.) */
extern uint16_t *fp_menu_fb;
extern int fp_menu_w, fp_menu_h;

void fp_lcd_flush(void);
void fp_lcd_wait(void);
int  fpj_lcd_apply_portrait(void);
void fpj_lcd_set_gram_repin(int on);
void fpj_lcd_gram_reset(void);
void fpj_lcdc_wait_frame(void);
int  fpj_lcd_is_portrait(void);
void sys_lcd_write(int cmd, const uint8_t *d, unsigned n);

uint32_t fp_time_ms(void);
void     fp_sleep_ms(uint32_t ms);

/* Keypad enum for fp_menu.c */
typedef enum {
    KP_NONE = 0,
    KP_UP, KP_DOWN, KP_LEFT, KP_RIGHT, KP_CENTER,
    KP_SOFT1, KP_SOFT2,
    KP_0, KP_1, KP_2, KP_3, KP_4,
    KP_5, KP_6, KP_7, KP_8, KP_9,
    KP_STAR, KP_POUND,
    KP_VOLUP, KP_VOLDN, KP_SIDE,
    KP_MAX
} fp_key_t;

int fp_key_event(fp_key_t *key, int *pressed);

/* Shared streaming RGB565 -> 24-bit BMP shot writer (lcdui.c) */
int diag_save_bmp_buf(const char *path, const uint16_t *fb, int pw, int ph,
                      const uint16_t *clean_strip, int strip_y0, int strip_h);
int diag_save_next_shot(const uint16_t *fb, int pw, int ph,
                        const uint16_t *clean_strip, int strip_y0, int strip_h,
                        int *idx_io);

/* Cold-boot SC6531E USB device controller & raw bulk transport */
int      fp_usb_init(void);
int      fp_usb_read(void *dst, unsigned len);
int      fp_usb_write(const void *src, unsigned len);
unsigned fp_usb_available(void);
void     fp_usb_reset(void);
void     fpj_usb_pump(void);

#endif /* FPJ2ME_PLATFORM_H */
