/*
 * fpj2me — fp_menu.c : minimal on-phone game picker (TARGET ONLY —
 * pulls in fpdoom's microfat; not compiled by tests/run.sh).
 *
 * Layout on the 128x160 vertical window (8x8 font, 16 cols x 20 rows):
 *   row 0      title "fpj2me" (left) + "<sel>/<total>" (right)
 *   row 1      thin horizontal divider
 *   rows 2..18 jar list, 17 visible, vertical scroll + right scrollbar
 *   row 19     footer: "<N> games" left, panel w1xh1 right (diagnostic)
 *
 * Keys:  UP/2 = up   DOWN/8 = down (auto-repeat, wraps at ends)
 *        OK/5/LSOFT = launch   RSOFT = exit
 *        last entry is "< exit >"
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "syscode.h"        /* fpdoom HAL: sys_event, sys_data          */
#include "platform.h"       /* fp_key_event / keys                      */
#include "fp_font.h"
#include "fp_menu.h"
#include "menu_meta.h"
#include "menu_shots.h"
#include "menu_cfg.h"

#include "fatfile.h"        /* microfat.h + fatdata_glob                */

extern int plat_can_alloc(size_t n);

#define MENU_MAX           64
#define MENU_NAME_MAX      48
#define MENU_TITLE_MAX     40
#define MENU_ICON_PATH_MAX 64
#define ICON_CACHE_N       16
#define MENU_PIN_N         2      /* Image Viewer, Settings             */

/* ---- colors (RGB565) ------------------------------------------------- */
#define C_BG      0x0000      /* pure black list background               */
#define C_HDR_BG  0x0862      /* subtle slate header / footer bar         */
#define C_TITLE   0xFFFF      /* crisp white                              */
#define C_MUTED   0x9CF3      /* cool slate gray (counts / footer)        */
#define C_TEXT    0xDEFB      /* soft off-white (unselected items)        */
#define C_EXIT    0xFC8E      /* soft coral (unselected < exit >)         */
#define C_PIN     0x2FE8      /* vibrant green (pinned tools)             */
#define C_SEL_BG  0x1A93      /* deep ocean blue-teal selection pill      */
#define C_SEL_FG  0xFFFF      /* crisp white (selected text)              */
#define C_ACCENT  0x3E7F      /* bright cyan-blue accent bar / thumb      */
#define C_DIV     0x10A2      /* subtle row hairline divider              */
#define C_TRACK   0x2124      /* scrollbar track / footer divider         */

/* ---- layout (DejaVu Sans Condensed, 13 px) --------------------------- */
#define HDR_H     18
#define FOOT_H    17
#define LIST_PAD  3
#define ROW_H     15          /* 13 px glyph + comfortable spacing        */
#define LIST_Y0   (HDR_H + LIST_PAD)
#define LIST_H    (fp_menu_h - LIST_Y0 - FOOT_H - 1)
#define LIST_ROWS (LIST_H / ROW_H > 0 ? LIST_H / ROW_H : 1)

typedef struct {
    char names[MENU_MAX][MENU_NAME_MAX];
    char titles[MENU_MAX][MENU_TITLE_MAX];
    char icon_paths[MENU_MAX][MENU_ICON_PATH_MAX];
    int  n;
} MenuList;

typedef struct {
    int      idx;
    int8_t   state;         /* 0 = empty, 1 = decoded, -1 = missing/err */
    uint16_t rgb[MENU_ICON_SZ * MENU_ICON_SZ];
    uint16_t mask[MENU_ICON_SZ];
} IconSlot;

static MenuList ml;
static IconSlot icon_cache[ICON_CACHE_N];
static int menu_last_count;

static void display_name(const char *jar, char *out, int outsz);

int fp_menu_last_count(void) { return menu_last_count; }

/* ---- scan: every non-dir *.jar in the current directory ------------- */
static int ends_with_jar(const char *name, int len)
{
    if (len < 5) return 0;                       /* "a.jar" is 5 chars  */
    const char *e = name + len - 4;
    return (e[0] | 32) == '.' && (e[1] | 32) == 'j'
        && (e[2] | 32) == 'a' && (e[3] | 32) == 'r';
}

static int scan_cb(void *ud, fat_entry_t *ent, const char *name)
{
    MenuList *m = (MenuList *)ud;
    if (m->n >= MENU_MAX) return 1;              /* stop enumeration    */
    if (ent->entry.attr & FAT_ATTR_DIR) return 0;
    int len = (int)strlen(name);
    if (len >= MENU_NAME_MAX || !ends_with_jar(name, len)) return 0;
    strcpy(m->names[m->n++], name);
    return 0;
}

static int cmp_names(const void *pa, const void *pb)
{
    const char *a = (const char *)pa, *b = (const char *)pb;
    while (*a && *b) {
        unsigned ca = (unsigned char)*a++, cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return (int)ca - (int)cb;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

static void menu_scan(void)
{
    memset(&ml, 0, sizeof ml);
    memset(icon_cache, 0, sizeof icon_cache);
    for (int i = 0; i < ICON_CACHE_N; i++) icon_cache[i].idx = -1;

    unsigned clust = fat_dir_clust(&fatdata_glob, ".");
    if (clust) fat_enum_name(&fatdata_glob, clust, scan_cb, &ml);

    /* Populate real MIDlet-Name / MIDlet-1 titles and icon paths (handles closed immediately). */
    for (int i = 0; i < ml.n; i++) {
        char mtitle[MENU_TITLE_MAX];
        mtitle[0] = 0;
        ml.icon_paths[i][0] = 0;
        menu_meta_read(ml.names[i], mtitle, (int)sizeof mtitle,
                       ml.icon_paths[i], MENU_ICON_PATH_MAX);
        if (mtitle[0]) {
            strncpy(ml.titles[i], mtitle, MENU_TITLE_MAX - 1);
            ml.titles[i][MENU_TITLE_MAX - 1] = 0;
        } else {
            display_name(ml.names[i], ml.titles[i], MENU_TITLE_MAX);
        }
    }

    if (ml.n > 1) {                              /* insertion sort by title */
        char tn[MENU_NAME_MAX], tt[MENU_TITLE_MAX], ti[MENU_ICON_PATH_MAX];
        for (int i = 1; i < ml.n; i++) {
            strcpy(tn, ml.names[i]);
            strcpy(tt, ml.titles[i]);
            strcpy(ti, ml.icon_paths[i]);
            int j = i;
            while (j > 0 && cmp_names(ml.titles[j - 1], tt) > 0) {
                strcpy(ml.names[j], ml.names[j - 1]);
                strcpy(ml.titles[j], ml.titles[j - 1]);
                strcpy(ml.icon_paths[j], ml.icon_paths[j - 1]);
                j--;
            }
            strcpy(ml.names[j], tn);
            strcpy(ml.titles[j], tt);
            strcpy(ml.icon_paths[j], ti);
        }
    }
    menu_last_count = ml.n;
}

static const IconSlot *menu_get_icon(int idx)
{
    if (idx < 0 || idx >= ml.n) return NULL;
    IconSlot *slot = &icon_cache[idx & (ICON_CACHE_N - 1)];
    if (slot->idx == idx && slot->state != 0) return slot;
    slot->idx = idx;
    if (ml.icon_paths[idx][0] &&
        menu_meta_load_icon(ml.names[idx], ml.icon_paths[idx],
                            slot->rgb, slot->mask, MENU_ICON_SZ)) {
        slot->state = 1;
    } else {
        slot->state = -1;
    }
    return slot;
}

static void draw_icon(int x, int y, int idx, int selected)
{
    const IconSlot *slot = menu_get_icon(idx);
    if (slot && slot->state == 1 && fp_menu_fb) {
        for (int r = 0; r < MENU_ICON_SZ; r++) {
            int py = y + r;
            if (py < 0 || py >= fp_menu_h) continue;
            uint16_t m = slot->mask[r];
            uint16_t *drow = fp_menu_fb + py * fp_menu_w;
            const uint16_t *srow = slot->rgb + r * MENU_ICON_SZ;
            for (int c = 0; c < MENU_ICON_SZ; c++) {
                int px = x + c;
                if ((m & (1u << c)) && px >= 0 && px < fp_menu_w)
                    drow[px] = srow[c];
            }
        }
        return;
    }
    /* Subtle 4x4 fallback dot when icon is missing or unreadable */
    uint16_t col = selected ? C_ACCENT : C_MUTED;
    fp_fill_rrect(x + 4, y + 4, 4, 4, col);
}

/* ---- drawing ---------------------------------------------------------- */
/* display name: basename without ".jar"; SFN-only-uppercase names are
 * lowercased for looks ("AC.JAR" -> "ac", "Gangstar.jar" -> "Gangstar") */
static void display_name(const char *jar, char *out, int outsz)
{
    int len = (int)strlen(jar);
    if (len >= 4 && (jar[len - 4] | 32) == '.') len -= 4;  /* strip .jar */
        if (len >= outsz) len = outsz - 1;

    int any_lower = 0;
    for (int i = 0; i < len; i++)
        if (jar[i] >= 'a' && jar[i] <= 'z') { any_lower = 1; break; }

    for (int i = 0; i < len; i++) {
        char c = jar[i];
        if (!any_lower && c >= 'A' && c <= 'Z') c = (char)(c + 32);
        out[i] = c;
    }
    if (len == 0) { out[0] = '?'; len = 1; }     /* e.g. ".jar"          */
    out[len] = 0;
}

/* ---- marquee timing for long selected titles (medium speed ~30 px/s) - */
#define MQ_PAUSE_MS   800u
#define MQ_MS_PER_PX  33u

static int calc_marquee_px(int overflow, uint32_t elapsed_ms)
{
    uint32_t slide_ms, half_ms, cycle_ms, ph;
    if (overflow <= 0) return 0;
    slide_ms = (uint32_t)overflow * MQ_MS_PER_PX;
    half_ms = MQ_PAUSE_MS + slide_ms;
    cycle_ms = half_ms * 2u;
    ph = elapsed_ms % cycle_ms;
    if (ph < MQ_PAUSE_MS) return 0;
    if (ph < half_ms) return (int)((ph - MQ_PAUSE_MS) / MQ_MS_PER_PX);
    ph -= half_ms;
    if (ph < MQ_PAUSE_MS) return overflow;
    return overflow - (int)((ph - MQ_PAUSE_MS) / MQ_MS_PER_PX);
}

static int menu_text_max_w(int total)
{
    int rows = LIST_ROWS;
    int has_scroll = (total > rows);
    int list_w = has_scroll ? (fp_menu_w - 6) : (fp_menu_w - 2);
    int text_x = 6 + MENU_ICON_SZ + 4;
    return list_w - text_x - 3;
}

static void draw_menu(int sel, int top, int mq_px)
{
    char buf[MENU_TITLE_MAX + 4];
    int total = MENU_PIN_N + ml.n + 1;           /* pins + jars + exit   */
    int exit_idx = MENU_PIN_N + ml.n;
    int rows = LIST_ROWS;
    int has_scroll = (total > rows);
    int list_w = has_scroll ? (fp_menu_w - 6) : (fp_menu_w - 2);
    int icon_x = 6;
    int text_x = icon_x + MENU_ICON_SZ + 4;
    int text_max_w = list_w - text_x - 3;
    int text_dy = (ROW_H - fp_sans_height()) / 2;
    int icon_dy = (ROW_H - MENU_ICON_SZ) / 2;
    int hdr_ty = (HDR_H - 1 - fp_sans_height()) / 2;
    int foot_y = fp_menu_h - FOOT_H;
    int foot_ty = foot_y + (FOOT_H - fp_sans_height()) / 2;

    if (text_dy < 0) text_dy = 0;
    if (icon_dy < 0) icon_dy = 0;
    if (hdr_ty < 0) hdr_ty = 0;

    fp_fill_rect(0, 0, fp_menu_w, fp_menu_h, C_BG);

    /* header bar: bold title left, position right, accent bottom rule   */
    fp_fill_rect(0, 0, fp_menu_w, HDR_H - 1, C_HDR_BG);
    fp_fill_rect(0, HDR_H - 1, fp_menu_w, 1, C_ACCENT);
    fp_sans_text(5, hdr_ty, "fpj2me", C_TITLE, 1);
    snprintf(buf, sizeof buf, "%d/%d", sel + 1, total);
    fp_sans_text_r(fp_menu_w - 5, hdr_ty, buf, C_MUTED, 0);

    /* vertical scrollable list: pinned green tools, JARs, Exit          */
    for (int i = 0; i < rows; i++) {
        int idx = top + i;
        int y   = LIST_Y0 + i * ROW_H;
        const char *label;
        int is_pin = (idx < MENU_PIN_N);
        int is_exit = (idx == exit_idx);
        int jar_idx = idx - MENU_PIN_N;

        if (idx >= total) break;

        if (idx == 0) label = "Image Viewer";
        else if (idx == 1) label = "Settings";
        else if (is_exit) label = "Exit";
        else label = ml.titles[jar_idx];

        if (idx == sel) {
            fp_fill_rrect(2, y, list_w - 1, ROW_H - 1, C_SEL_BG);
            fp_fill_rect(2, y + 2, 2, ROW_H - 5, is_pin ? C_PIN : C_ACCENT);
            if (is_pin) fp_fill_rrect(icon_x + 3, y + icon_dy + 3, 6, 6, C_PIN);
            else if (is_exit) fp_fill_rrect(icon_x + 4, y + icon_dy + 4, 4, 4, C_EXIT);
            else draw_icon(icon_x, y + icon_dy, jar_idx, 1);

            if (!is_pin && !is_exit && fp_sans_width(label, 1) > text_max_w)
                fp_sans_text_scroll(text_x, y + text_dy, text_max_w, mq_px, label, C_SEL_FG, 1);
            else
                fp_sans_text_clip(text_x, y + text_dy, text_max_w, label, is_pin ? C_PIN : C_SEL_FG, 1);
        } else {
            uint16_t fg = is_pin ? C_PIN : (is_exit ? C_EXIT : C_TEXT);
            if (is_pin) fp_fill_rrect(icon_x + 3, y + icon_dy + 3, 6, 6, C_PIN);
            else if (is_exit) fp_fill_rrect(icon_x + 4, y + icon_dy + 4, 4, 4, C_EXIT);
            else draw_icon(icon_x, y + icon_dy, jar_idx, 0);
            fp_sans_text_clip(text_x, y + text_dy, text_max_w, label, fg, is_pin ? 1 : 0);
            if (i + 1 < rows && idx + 1 < total && idx + 1 != sel) {
                uint16_t dcol = (idx == MENU_PIN_N - 1) ? C_PIN : C_DIV;
                fp_fill_rect(idx == MENU_PIN_N - 1 ? 4 : text_x, y + ROW_H - 1,
                             idx == MENU_PIN_N - 1 ? list_w - 6 : list_w - text_x - 2, 1, dcol);
            }
        }
        /* Keep pinned tools visually separated even when row 1 or 2 is selected */
        if (idx == MENU_PIN_N - 1 && i + 1 < rows && idx + 1 < total && idx != sel && idx + 1 == sel) {
            fp_fill_rect(4, y + ROW_H - 1, list_w - 6, 1, C_PIN);
        }
    }

    /* right-edge vertical scrollbar when list overflows screen          */
    if (has_scroll) {
        int track_y = LIST_Y0 + 1;
        int track_h = rows * ROW_H - 2;
        int max_top = total - rows;
        int thumb_h = (track_h * rows) / total;
        int thumb_y;
        if (thumb_h < 10) thumb_h = 10;
        thumb_y = track_y + ((track_h - thumb_h) * top) / max_top;

        fp_fill_rect(fp_menu_w - 3, track_y, 2, track_h, C_TRACK);
        fp_fill_rect(fp_menu_w - 3, thumb_y, 2, thumb_h, C_ACCENT);
    }

    /* footer bar: game count left + panel geometry right                */
    fp_fill_rect(0, foot_y, fp_menu_w, 1, C_TRACK);
    fp_fill_rect(0, foot_y + 1, fp_menu_w, FOOT_H - 1, C_HDR_BG);
    snprintf(buf, sizeof buf, "%d game%s", ml.n, ml.n == 1 ? "" : "s");
    fp_sans_text(5, foot_ty, buf, C_MUTED, 0);
    snprintf(buf, sizeof buf, "%dx%d",
             (int)sys_data.display.w1, (int)sys_data.display.h1);
    fp_sans_text_r(fp_menu_w - 5, foot_ty, buf, C_MUTED, 0);
}

/* ---- input with auto-repeat ------------------------------------------ */
static int menu_move(int sel, int d)
{
    int last = MENU_PIN_N + ml.n;                 /* pins + jars + exit   */
    if (last <= 0) return 0;
    if (d == -1 && sel == 0)    return last;      /* wrap top -> bottom   */
    if (d == +1 && sel == last) return 0;         /* wrap bottom -> top   */
    sel += d;
    if (sel < 0)    sel = 0;
    if (sel > last) sel = last;
    return sel;
}

static void drain_keys(void)
{
    fp_key_t k; int pressed;
    int lim = 64;
    while (lim-- > 0 && fp_key_event(&k, &pressed)) {}
}

#define MENU_OV_H 17

typedef struct {
    int       on;
    int       star_down;
    int       pound_swallow;
    uint32_t  star_ms;
    int       shot_idx;
    int       shot_ok;
    uint32_t  shot_until;
    char      shot_msg[12];
    uint16_t *strip;
    int       strip_w;
    int       strip_h;
} MenuOverlay;

static void menu_ov_free(MenuOverlay *ov)
{
    if (ov->strip) {
        free(ov->strip);
        ov->strip = NULL;
    }
    ov->strip_w = 0;
    ov->strip_h = 0;
}

static void menu_ov_capture(MenuOverlay *ov)
{
    if (!fp_menu_fb || fp_menu_w <= 0 || fp_menu_h <= 0) return;
    int h = fp_menu_h > MENU_OV_H ? MENU_OV_H : fp_menu_h;
    int y0 = fp_menu_h - h;
    size_t bytes = (size_t)fp_menu_w * (size_t)h * sizeof(uint16_t);
    if (!ov->strip || ov->strip_w != fp_menu_w || ov->strip_h != h) {
        menu_ov_free(ov);
        if (!plat_can_alloc(bytes + 256u)) return;
        ov->strip = malloc(bytes);
        if (!ov->strip) return;
        ov->strip_w = fp_menu_w;
        ov->strip_h = h;
    }
    memcpy(ov->strip, fp_menu_fb + (size_t)y0 * (size_t)fp_menu_w, bytes);
}

static void menu_ov_restore(const MenuOverlay *ov)
{
    if (!fp_menu_fb || !ov->strip || ov->strip_w != fp_menu_w || ov->strip_h <= 0 || ov->strip_h > fp_menu_h) return;
    int y0 = fp_menu_h - ov->strip_h;
    memcpy(fp_menu_fb + (size_t)y0 * (size_t)fp_menu_w, ov->strip,
           (size_t)fp_menu_w * (size_t)ov->strip_h * sizeof(uint16_t));
}

static void menu_ov_draw(const MenuOverlay *ov, uint32_t now)
{
    if (!ov->on || !fp_menu_fb) return;
    int h = fp_menu_h > MENU_OV_H ? MENU_OV_H : fp_menu_h;
    int y0 = fp_menu_h - h;
    int ty = y0 + (h - fp_sans_height()) / 2;
    if (ty < y0) ty = y0;
    fp_fill_rect(0, y0, fp_menu_w, 1, 0x07FF);
    fp_fill_rect(0, y0 + 1, fp_menu_w, h - 1, 0x0000);
    if (ov->shot_msg[0] && (int32_t)(ov->shot_until - now) > 0) {
        fp_sans_text(5, ty, ov->shot_msg, ov->shot_ok ? C_PIN : 0xF800, 1);
    } else {
        fp_sans_text(5, ty, "0:SHOT", 0xFFE0, 1);
    }
    fp_sans_text_r(fp_menu_w - 5, ty, "*+#:OFF", C_MUTED, 0);
}

int fp_menu_run(char *sel_out, int sel_sz)
{
    int sel = 0, top = 0, redraw = 1;
    int hold = 0;                                 /* -1 up, +1 down       */
    uint32_t hold_since = 0, rep_next = 0;
    uint32_t mq_t0 = fp_time_ms();
    int mq_px = 0;
    MenuOverlay ov;
    memset(&ov, 0, sizeof ov);

    menu_scan();
    sel_out[0] = 0;
    /* Keep Image Viewer, Settings, and Exit accessible even when ml.n == 0. */

    for (;;) {
        int total = MENU_PIN_N + ml.n + 1;
        uint32_t now = fp_time_ms();
        if (ov.shot_msg[0] && (int32_t)(ov.shot_until - now) <= 0) {
            ov.shot_msg[0] = 0;
            if (ov.on) redraw = 1;
        }
        if (redraw) {
            int max_top = total - LIST_ROWS;
            if (max_top < 0) max_top = 0;

            if (sel < top) top = sel;
            if (sel >= top + LIST_ROWS) top = sel - LIST_ROWS + 1;
            if (top > max_top) top = max_top;
            if (top < 0) top = 0;

            draw_menu(sel, top, mq_px);
            if (ov.on) {
                menu_ov_capture(&ov);
                menu_ov_draw(&ov, now);
            }
            fp_lcd_flush();                       /* show only when dirty */
            fp_lcd_wait();
            redraw = 0;
        }

        fp_sleep_ms(10);

        fp_key_t k; int pressed;
        while (fp_key_event(&k, &pressed)) {
            if (!pressed) {
                if ((k == KP_UP || k == KP_2) && hold < 0) hold = 0;
                if ((k == KP_DOWN || k == KP_8) && hold > 0) hold = 0;
                if (k == KP_STAR) ov.star_down = 0;
                if (k == KP_POUND && ov.pound_swallow) { ov.pound_swallow = 0; continue; }
                continue;
            }
            if (k == KP_STAR) {
                ov.star_down = 1;
                ov.star_ms = fp_time_ms();
                continue;
            }
            if (k == KP_POUND) {
                uint32_t t = fp_time_ms();
                if (ov.star_down || (ov.star_ms != 0 && (t - ov.star_ms) < 600u)) {
                    ov.star_ms = 0;
                    ov.pound_swallow = 1;
                    ov.on = !ov.on;
                    if (!ov.on) {
                        menu_ov_restore(&ov);
                        menu_ov_free(&ov);
                        ov.shot_msg[0] = 0;
                    }
                    redraw = 1;
                }
                continue;
            }
            if (ov.on && k == KP_0) {
                int strip_y0 = fp_menu_h > ov.strip_h ? fp_menu_h - ov.strip_h : 0;
                const uint16_t *clean = (ov.strip && ov.strip_w == fp_menu_w && ov.strip_h > 0) ? ov.strip : NULL;
                int ok = diag_save_next_shot(fp_menu_fb, fp_menu_w, fp_menu_h, clean, strip_y0, ov.strip_h, &ov.shot_idx);
                ov.shot_ok = ok;
                snprintf(ov.shot_msg, sizeof ov.shot_msg, "%s", ok ? "BMP OK" : "BMP ERR");
                ov.shot_until = fp_time_ms() + 2000u;
                redraw = 1;
                continue;
            }
            switch (k) {
                case KP_UP: case KP_2:
                    sel = menu_move(sel, -1);
                    hold = -1; hold_since = rep_next = fp_time_ms();
                    mq_t0 = hold_since; mq_px = 0;
                    redraw = 1; break;
                case KP_DOWN: case KP_8:
                    sel = menu_move(sel, +1);
                    hold = +1; hold_since = rep_next = fp_time_ms();
                    mq_t0 = hold_since; mq_px = 0;
                    redraw = 1; break;
                case KP_CENTER: case KP_5: case KP_SOFT1:
                    if (sel == 0) {
                        menu_ov_free(&ov); ov.on = 0; ov.shot_msg[0] = 0;
                        fp_shots_viewer_run();
                        drain_keys();
                        hold = 0; mq_t0 = fp_time_ms(); mq_px = 0; redraw = 1;
                        break;
                    }
                    if (sel == 1) {
                        menu_ov_free(&ov); ov.on = 0; ov.shot_msg[0] = 0;
                        fp_settings_run();
                        drain_keys();
                        hold = 0; mq_t0 = fp_time_ms(); mq_px = 0; redraw = 1;
                        break;
                    }
                    if (sel < MENU_PIN_N + ml.n) {
                        int jar_idx = sel - MENU_PIN_N;
                        strncpy(sel_out, ml.names[jar_idx], (size_t)sel_sz - 1);
                        sel_out[sel_sz - 1] = 0;
                        menu_ov_free(&ov);
                        return 1;
                    }
                    menu_ov_free(&ov);
                    return 0;                         /* <exit> selected      */
                case KP_SOFT2:
                    menu_ov_free(&ov);
                    return 0;
                default: break;
            }
        }

        /* auto-repeat after 350 ms, then every 150 ms                  */
        if (hold) {
            uint32_t now = fp_time_ms();
            if ((int32_t)(now - rep_next) >= 0) {
                if (now - hold_since < 350) rep_next = hold_since + 350;
                else {
                    sel = menu_move(sel, hold);
                    rep_next = now + 150;
                    mq_t0 = now; mq_px = 0;
                    redraw = 1;
                }
            }
        }

        /* update marquee offset only for overflowing selected title    */
        if (sel >= MENU_PIN_N && sel < MENU_PIN_N + ml.n) {
            int jar_idx = sel - MENU_PIN_N;
            int max_w = menu_text_max_w(total);
            int overflow = fp_sans_width(ml.titles[jar_idx], 1) - max_w;
            if (overflow > 0) {
                int npx = calc_marquee_px(overflow, fp_time_ms() - mq_t0);
                if (npx != mq_px) {
                    mq_px = npx;
                    redraw = 1;
                }
            } else if (mq_px != 0) {
                mq_px = 0;
                redraw = 1;
            }
        }
    }
}
