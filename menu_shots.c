/*
 * fpj2me unified — menu_shots.c : streaming row-by-row 24-bit BMP viewer.
 * Zero full-frame allocation; closes every FILE* immediately after use.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu_shots.h"

#ifdef FP_PHONE
#include "syscode.h"
#include "platform.h"
#include "fp_font.h"
#include "fatfile.h"
int plat_decline_pressed(void);
int plat_file_remove(const char *path);
int plat_can_alloc(size_t n);
#else
#include <dirent.h>
static int plat_file_remove(const char *path) { return remove(path); }
static int plat_can_alloc(size_t n) { (void)n; return 1; }
#endif

static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int ends_with_bmp(const char *name, int len) {
    if (len < 5) return 0;
    const char *e = name + len - 4;
    return (e[0] | 32) == '.' && (e[1] | 32) == 'b' &&
           (e[2] | 32) == 'm' && (e[3] | 32) == 'p';
}

static int cmp_desc(const char *a, const char *b) {
    while (*a && *b) {
        unsigned ca = (unsigned char)*a++, cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return (int)cb - (int)ca; /* reverse lexicographical: newest shot_XXXX first */
    }
    return (int)(unsigned char)*b - (int)(unsigned char)*a;
}

int bmp_header_parse(const uint8_t hdr[54],
                     int *w_out, int *h_out, int *top_down_out,
                     uint32_t *data_off_out, uint32_t *row_stride_out) {
    if (!hdr) return 0;
    if (hdr[0] != 'B' || hdr[1] != 'M') return 0;

    uint32_t data_off = rd32le(hdr + 10);
    uint32_t dib_size = rd32le(hdr + 14);
    int32_t raw_w = (int32_t)rd32le(hdr + 18);
    int32_t raw_h = (int32_t)rd32le(hdr + 22);
    uint16_t planes = rd16le(hdr + 26);
    uint16_t bpp = rd16le(hdr + 28);
    uint32_t comp = rd32le(hdr + 30);

    if (data_off < 54u || data_off > 65536u) return 0;
    if (dib_size < 40u) return 0;
    if (raw_w <= 0 || raw_w > 1024) return 0;
    if (raw_h == 0 || raw_h < -1024 || raw_h > 1024) return 0;
    if (planes != 1u || bpp != 24u || comp != 0u) return 0;

    int top_down = raw_h < 0;
    int abs_h = top_down ? -raw_h : raw_h;
    uint32_t row_stride = ((uint32_t)raw_w * 3u + 3u) & ~3u;

    if (w_out) *w_out = (int)raw_w;
    if (h_out) *h_out = abs_h;
    if (top_down_out) *top_down_out = top_down;
    if (data_off_out) *data_off_out = data_off;
    if (row_stride_out) *row_stride_out = row_stride;
    return 1;
}

int bmp_stream_draw(const char *path, uint16_t *fb, int fb_w, int fb_h) {
    if (!path || !fb || fb_w <= 0 || fb_h <= 0) return 0;

    FILE *f = fopen(path, "rb");
    if (!f) return 0;

    uint8_t hdr[54];
    int w = 0, h = 0, top_down = 0;
    uint32_t data_off = 0, row_stride = 0;
    uint8_t *row = NULL;
    int ok = 0;

    if (fread(hdr, 1, 54, f) != 54) goto done;
    if (!bmp_header_parse(hdr, &w, &h, &top_down, &data_off, &row_stride)) goto done;

    if (fseek(f, 0, SEEK_END) != 0) goto done;
    long fsize = ftell(f);
    if (fsize < 0 || (uint64_t)fsize < (uint64_t)data_off + (uint64_t)row_stride * (uint64_t)h) goto done;
    if (fseek(f, (long)data_off, SEEK_SET) != 0) goto done;

    if (!plat_can_alloc(row_stride + 512u)) goto done;
    row = malloc(row_stride);
    if (!row) goto done;

    int ox = (fb_w - w) / 2;
    int oy = (fb_h - h) / 2;
    if (ox > 0 || oy > 0 || ox + w < fb_w || oy + h < fb_h)
        memset(fb, 0, (size_t)fb_w * (size_t)fb_h * 2u);

    int sx0 = ox < 0 ? -ox : 0;
    int sx1 = ox + w > fb_w ? fb_w - ox : w;

    for (int r = 0; r < h; r++) {
        if (fread(row, 1, row_stride, f) != row_stride) goto done;
        int dy = top_down ? (oy + r) : (oy + (h - 1 - r));
        if (dy < 0 || dy >= fb_h || sx0 >= sx1) continue;
        uint16_t *dst = fb + (size_t)dy * (size_t)fb_w + (size_t)(ox + sx0);
        const uint8_t *src = row + (size_t)sx0 * 3u;
        for (int x = sx0; x < sx1; x++, src += 3) {
            unsigned b = src[0], g = src[1], red = src[2];
            *dst++ = (uint16_t)(((red & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
        }
    }
    ok = 1;

done:
    free(row);
    fclose(f);
    return ok;
}

#ifdef FP_PHONE
typedef struct {
    char (*names)[SHOTS_NAME_MAX];
    int max_n;
    int n;
} ShotScan;

static int shot_scan_cb(void *ud, fat_entry_t *ent, const char *name) {
    ShotScan *s = (ShotScan *)ud;
    if (s->n >= s->max_n) return 1;
    if (ent->entry.attr & FAT_ATTR_DIR) return 0;
    int len = (int)strlen(name);
    if (len >= SHOTS_NAME_MAX || !ends_with_bmp(name, len)) return 0;
    strcpy(s->names[s->n++], name);
    return 0;
}
#endif

static void sort_shots_desc(char names[][SHOTS_NAME_MAX], int n) {
    char tmp[SHOTS_NAME_MAX];
    for (int i = 1; i < n; i++) {
        strcpy(tmp, names[i]);
        int j = i;
        while (j > 0 && cmp_desc(names[j - 1], tmp) > 0) {
            strcpy(names[j], names[j - 1]);
            j--;
        }
        strcpy(names[j], tmp);
    }
}

int bmp_scan_dir(const char *dir_path, char names[][SHOTS_NAME_MAX], int max_n) {
    if (!dir_path || !names || max_n <= 0) return 0;
    int n = 0;
#ifdef FP_PHONE
    unsigned clust = fat_dir_clust(&fatdata_glob, dir_path);
    if (clust) {
        ShotScan sc = { names, max_n, 0 };
        fat_enum_name(&fatdata_glob, clust, shot_scan_cb, &sc);
        n = sc.n;
    }
#else
    DIR *d = opendir(dir_path);
    if (!d) return 0;
    struct dirent *e;
    while (n < max_n && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        int len = (int)strlen(e->d_name);
        if (len >= SHOTS_NAME_MAX || !ends_with_bmp(e->d_name, len)) continue;
        strcpy(names[n++], e->d_name);
    }
    closedir(d);
#endif
    if (n > 1) sort_shots_desc(names, n);
    return n;
}

#ifdef FP_PHONE
#define C_BG      0x0000
#define C_BAR     0x0862
#define C_ACCENT  0x3E7F
#define C_TEXT    0xFFFF
#define C_MUTED   0x9CF3
#define C_WARN    0xFBE0
#define C_DANGER  0xF800
#define C_OK      0x2FE8

static void show_empty_shots(void) {
    int ty = (fp_menu_h - fp_sans_height()) / 2 - 8;
    fp_fill_rect(0, 0, fp_menu_w, fp_menu_h, C_BG);
    fp_fill_rect(0, 0, fp_menu_w, 17, C_BAR);
    fp_fill_rect(0, 17, fp_menu_w, 1, C_OK);
    fp_sans_text(5, 2, "Image Viewer", C_TEXT, 1);

    fp_sans_text(10, ty, "No screenshots", C_MUTED, 1);
    fp_sans_text(10, ty + 16, "Back to return", C_ACCENT, 0);
    fp_lcd_flush();
    fp_lcd_wait();

    int pb_prev = plat_decline_pressed();
    int pb_armed = !pb_prev;
    for (;;) {
        fp_key_t k; int pressed;
        while (fp_key_event(&k, &pressed)) {
            if (pressed && (k == KP_SOFT2 || k == KP_CENTER || k == KP_5 || k == KP_SOFT1))
                return;
        }
        int pb = plat_decline_pressed();
        if (!pb) pb_armed = 1;
        else if (pb_armed && !pb_prev) return;
        pb_prev = pb;
        fp_sleep_ms(16);
    }
}

static void draw_shot_footer(const char *msg, uint16_t fg, uint16_t bar_col) {
    int fh = fp_sans_height() + 4;
    int fy = fp_menu_h - fh;
    fp_fill_rect(0, fy - 1, fp_menu_w, 1, bar_col);
    fp_fill_rect(0, fy, fp_menu_w, fh, C_BAR);
    fp_sans_text_clip(4, fy + 2, fp_menu_w - 8, msg, fg, 0);
}

void fp_shots_viewer_run(void) {
    static char names[SHOTS_MAX][SHOTS_NAME_MAX];
    int count = bmp_scan_dir(SHOTS_DIR, names, SHOTS_MAX);
    if (count <= 0) {
        show_empty_shots();
        return;
    }

    int cur = 0;
    int show_info = 1;
    int del_stage = 0; /* 0 = normal, 1 = "0:DEL?", 2 = "0:SURE DEL?" */
    uint32_t flash_until = 0;
    char flash_msg[24];
    flash_msg[0] = 0;
    int redraw = 1;
    int pb_prev = plat_decline_pressed();
    int pb_armed = !pb_prev;

    for (;;) {
        uint32_t now = fp_time_ms();
        if (flash_msg[0] && (int32_t)(now - flash_until) >= 0) {
            flash_msg[0] = 0;
            redraw = 1;
        }

        if (redraw) {
            char full[96];
            snprintf(full, sizeof full, "%s/%s", SHOTS_DIR, names[cur]);
            if (!bmp_stream_draw(full, fp_menu_fb, fp_menu_w, fp_menu_h)) {
                fp_fill_rect(0, 0, fp_menu_w, fp_menu_h, C_BG);
                fp_sans_text(8, fp_menu_h / 2 - 8, "Bad BMP file", C_DANGER, 1);
            }
            if (flash_msg[0]) {
                draw_shot_footer(flash_msg, C_OK, C_OK);
            } else if (del_stage == 1) {
                draw_shot_footer("0:DEL? (other:no)", C_WARN, C_WARN);
            } else if (del_stage == 2) {
                draw_shot_footer("0:SURE DEL?", C_DANGER, C_DANGER);
            } else if (show_info) {
                char info[80];
                snprintf(info, sizeof info, "%s %d/%d", names[cur], cur + 1, count);
                draw_shot_footer(info, C_TEXT, C_ACCENT);
            }
            fp_lcd_flush();
            fp_lcd_wait();
            redraw = 0;
        }

        fp_key_t k; int pressed;
        while (fp_key_event(&k, &pressed)) {
            if (!pressed) continue;
            if (k == KP_SOFT2) return;
            if (k == KP_0) {
                if (del_stage == 0) {
                    del_stage = 1;
                    redraw = 1;
                } else if (del_stage == 1) {
                    del_stage = 2;
                    redraw = 1;
                } else {
                    char full[96];
                    snprintf(full, sizeof full, "%s/%s", SHOTS_DIR, names[cur]);
                    int ok = (plat_file_remove(full) == 0);
                    del_stage = 0;
                    if (ok) {
                        for (int i = cur; i + 1 < count; i++)
                            strcpy(names[i], names[i + 1]);
                        count--;
                        if (count <= 0) {
                            show_empty_shots();
                            return;
                        }
                        if (cur >= count) cur = count - 1;
                        snprintf(flash_msg, sizeof flash_msg, "DELETED");
                        flash_until = fp_time_ms() + 900u;
                    } else {
                        snprintf(flash_msg, sizeof flash_msg, "DEL ERR");
                        flash_until = fp_time_ms() + 1200u;
                    }
                    redraw = 1;
                }
                continue;
            }
            /* Any non-0 key cancels delete confirmation first */
            if (del_stage != 0) {
                del_stage = 0;
                redraw = 1;
                continue;
            }
            switch (k) {
            case KP_UP: case KP_LEFT: case KP_2: case KP_4:
                cur = (cur - 1 + count) % count;
                redraw = 1;
                break;
            case KP_DOWN: case KP_RIGHT: case KP_8: case KP_6:
                cur = (cur + 1) % count;
                redraw = 1;
                break;
            case KP_CENTER: case KP_5: case KP_STAR:
                show_info = !show_info;
                redraw = 1;
                break;
            default:
                break;
            }
        }

        int pb = plat_decline_pressed();
        if (!pb) pb_armed = 1;
        else if (pb_armed && !pb_prev) return;
        pb_prev = pb;

        fp_sleep_ms(16);
    }
}
#else
void fp_shots_viewer_run(void) {}
#endif
