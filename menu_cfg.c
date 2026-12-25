/*
 * fpj2me unified — menu_cfg.c : live fpjvm.cfg editor & format-preserving
 * atomic writer (preserves comments, blank lines, and unknown keys).
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "menu_cfg.h"

#ifdef FP_PHONE
#include "syscode.h"
#include "platform.h"
#include "fp_font.h"
int plat_decline_pressed(void);
int plat_file_remove(const char *path);
int plat_file_rename(const char *oldpath, const char *newpath);
int plat_can_alloc(size_t n);
void fpjvm_cfg_reload(void);
#else
static int plat_file_remove(const char *path) { return remove(path); }
static int plat_file_rename(const char *oldpath, const char *newpath) { return rename(oldpath, newpath); }
static int plat_can_alloc(size_t n) { (void)n; return 1; }
static void fpjvm_cfg_reload(void) {}
#endif

static void make_bak_path(const char *cfg_path, char *bak, size_t cap) {
    size_t l = strlen(cfg_path);
    if (l >= 4 && (!strcmp(cfg_path + l - 4, ".cfg") || !strcmp(cfg_path + l - 4, ".CFG"))) {
        if (l + 1 <= cap) {
            memcpy(bak, cfg_path, l - 4);
            memcpy(bak + l - 4, ".bak", 5);
            return;
        }
    }
    snprintf(bak, cap, "%s.bak", cfg_path);
}

static void recover_cfg_if_missing(const char *cfg_path) {
    FILE *probe = fopen(cfg_path, "rb");
    if (probe) { fclose(probe); return; }
    char bak[160];
    make_bak_path(cfg_path, bak, sizeof bak);
    FILE *bf = fopen(bak, "rb");
    if (!bf) return;
    fclose(bf);
    plat_file_rename(bak, cfg_path);
}

static int str_ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        unsigned ca = (unsigned char)*a++, cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return 0;
    }
    return *a == 0 && *b == 0;
}

int menu_cfg_init_items(MenuCfgItem *items, int max_items) {
    static const MenuCfgItem defaults[] = {
        { "err_log",       "err_log",       { "0", "1", NULL, NULL },            2, 0, 0 },
        { "key_log",       "key_log",       { "0", "1", NULL, NULL },            2, 0, 0 },
        { "swap",          "swap",          { "0", "1", NULL, NULL },            2, 0, 0 },
        { "vsync",         "vsync",         { "0", "1", NULL, NULL },            2, 1, 1 },
        { "jazelle",       "jazelle",       { "off", "loops", "auto", "on" },    4, 2, 2 },
        { "m3g_res_div",   "m3g_res_div",   { "0", "2", "3", "4" },              4, 0, 0 },
        { "m3g_skip_tiny", "m3g_skip_tiny", { "0", "2", "4", "6" },              4, 0, 0 },
        { "m3g_affine",    "m3g_affine",    { "0", "1", "2", "3" },              4, 0, 0 },
        { "m3d_all_float", "m3d_all_float", { "0", "1", NULL, NULL },            2, 0, 0 },
        { "fps_log",       "fps_log",       { "0", "1", NULL, NULL },            2, 0, 0 },
    };
    int n = (int)(sizeof defaults / sizeof defaults[0]);
    if (n > max_items) n = max_items;
    for (int i = 0; i < n; i++) items[i] = defaults[i];
    return n;
}

static int find_opt_idx(const MenuCfgItem *it, const char *val) {
    for (int i = 0; i < it->nopts; i++) {
        if (it->opts[i] && str_ci_eq(it->opts[i], val)) return i;
    }
    /* Special-case: m3g_res_div = 1 is equivalent to off (0) */
    if (!strcmp(it->key, "m3g_res_div") && !strcmp(val, "1")) return 0;
    return -1;
}

static int parse_kv_inplace(char *line, char **k_out, char **v_out) {
    char *hash = strchr(line, '#');
    if (hash) *hash = 0;
    char *eq = strchr(line, '=');
    if (!eq) return 0;
    *eq = 0;
    char *k = line;
    while (*k == ' ' || *k == '\t') k++;
    char *ke = k + strlen(k);
    while (ke > k && (unsigned char)ke[-1] <= ' ') *--ke = 0;
    char *v = eq + 1;
    while (*v == ' ' || *v == '\t') v++;
    char *ve = v + strlen(v);
    while (ve > v && (unsigned char)ve[-1] <= ' ') *--ve = 0;
    if (!*k) return 0;
    *k_out = k;
    *v_out = v;
    return 1;
}

int menu_cfg_load(const char *path, MenuCfgItem *items, int nitems) {
    if (!path || !items || nitems <= 0) return 0;
    recover_cfg_if_missing(path);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;

    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return 0; }
    if (sz > 16384) sz = 16384;
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 0; }

    if (!plat_can_alloc((size_t)sz + 512u)) { fclose(f); return 0; }
    char *buf = malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); return 0; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[got] = 0;

    char *p = buf;
    while (*p) {
        char *end = p;
        while (*end && *end != '\n') end++;
        char saved = *end;
        *end = 0;

        char *k = NULL, *v = NULL;
        if (parse_kv_inplace(p, &k, &v)) {
            for (int i = 0; i < nitems; i++) {
                if (!strcmp(k, items[i].key)) {
                    int idx = find_opt_idx(&items[i], v);
                    if (idx >= 0) {
                        items[i].val_idx = idx;
                        items[i].orig_idx = idx;
                    }
                    break;
                }
            }
        }
        p = saved ? end + 1 : end;
    }

    free(buf);
    return 1;
}

int menu_cfg_is_dirty(const MenuCfgItem *items, int nitems) {
    for (int i = 0; i < nitems; i++) {
        if (items[i].val_idx != items[i].orig_idx) return 1;
    }
    return 0;
}

static int match_key_in_line(const char *line, size_t len,
                             const MenuCfgItem *items, int nitems,
                             const char **inline_comment_out, size_t *comment_len_out) {
    /* Locate '#' (inline comment) and '=' before it */
    size_t hash_pos = len;
    for (size_t i = 0; i < len; i++) {
        if (line[i] == '#') { hash_pos = i; break; }
    }
    size_t eq_pos = hash_pos;
    for (size_t i = 0; i < hash_pos; i++) {
        if (line[i] == '=') { eq_pos = i; break; }
    }
    if (eq_pos >= hash_pos) return -1;

    size_t ks = 0;
    while (ks < eq_pos && (line[ks] == ' ' || line[ks] == '\t')) ks++;
    size_t ke = eq_pos;
    while (ke > ks && (line[ke - 1] == ' ' || line[ke - 1] == '\t')) ke--;
    size_t klen = ke - ks;
    if (klen == 0) return -1;

    for (int i = 0; i < nitems; i++) {
        if (strlen(items[i].key) == klen && !memcmp(line + ks, items[i].key, klen)) {
            if (inline_comment_out && comment_len_out) {
                if (hash_pos < len) {
                    /* Preserve whitespace right before '#' when possible */
                    size_t cs = hash_pos;
                    while (cs > eq_pos + 1 && (line[cs - 1] == ' ' || line[cs - 1] == '\t')) cs--;
                    *inline_comment_out = line + cs;
                    *comment_len_out = len - cs;
                } else {
                    *inline_comment_out = NULL;
                    *comment_len_out = 0;
                }
            }
            return i;
        }
    }
    return -1;
}

int menu_cfg_save_atomic(const char *cfg_path, const char *tmp_path,
                         const MenuCfgItem *items, int nitems) {
    if (!cfg_path || !tmp_path || !items || nitems <= 0 || nitems > 32) return 0;

    char bak_path[160];
    make_bak_path(cfg_path, bak_path, sizeof bak_path);

    char *old_buf = NULL;
    size_t old_len = 0;
    FILE *rf = fopen(cfg_path, "rb");
    int existed = (rf != NULL);
    if (rf) {
        int rd_ok = 0;
        if (fseek(rf, 0, SEEK_END) == 0) {
            long sz = ftell(rf);
            if (sz >= 0 && sz <= 16384 && fseek(rf, 0, SEEK_SET) == 0 && plat_can_alloc((size_t)sz + 512u)) {
                old_buf = malloc((size_t)sz + 1u);
                if (old_buf) {
                    old_len = fread(old_buf, 1, (size_t)sz, rf);
                    if (old_len == (size_t)sz) {
                        old_buf[old_len] = 0;
                        rd_ok = 1;
                    }
                }
            }
        }
        fclose(rf);
        if (!rd_ok) {
            free(old_buf);
            return 0;
        }
    }

    FILE *wf = fopen(tmp_path, "wb");
    if (!wf) {
        free(old_buf);
        return 0;
    }

    uint32_t seen_mask = 0;
    int write_ok = 1;
    int saw_trailing_nl = 1;
    int use_crlf = 0;

    if (old_buf && old_len > 0) {
        size_t pos = 0;
        while (pos < old_len && write_ok) {
            size_t ls = pos;
            while (pos < old_len && old_buf[pos] != '\n') pos++;
            int has_nl = (pos < old_len && old_buf[pos] == '\n');
            int has_cr = (pos > ls && old_buf[pos - 1] == '\r');
            if (has_cr && has_nl) use_crlf = 1;
            size_t content_len = (pos - ls) - (has_cr ? 1u : 0u);
            if (has_nl) pos++;
            saw_trailing_nl = has_nl;

            const char *cmt = NULL;
            size_t cmt_len = 0;
            int idx = match_key_in_line(old_buf + ls, content_len, items, nitems, &cmt, &cmt_len);
            if (idx >= 0 && items[idx].val_idx != items[idx].orig_idx) {
                const char *val = items[idx].opts[items[idx].val_idx];
                char out_line[160];
                int n = snprintf(out_line, sizeof out_line, "%s = %s", items[idx].key, val ? val : "0");
                if (n <= 0 || n >= (int)sizeof out_line || fwrite(out_line, 1, (size_t)n, wf) != (size_t)n)
                    write_ok = 0;
                if (write_ok && cmt && cmt_len > 0) {
                    if (fwrite(cmt, 1, cmt_len, wf) != cmt_len) write_ok = 0;
                }
                if (write_ok && has_cr && fwrite("\r", 1, 1, wf) != 1) write_ok = 0;
                if (write_ok && has_nl && fwrite("\n", 1, 1, wf) != 1) write_ok = 0;
                seen_mask |= (1u << (unsigned)idx);
            } else {
                if (idx >= 0) seen_mask |= (1u << (unsigned)idx);
                size_t raw_len = content_len + (has_cr ? 1u : 0u) + (has_nl ? 1u : 0u);
                if (raw_len > 0 && fwrite(old_buf + ls, 1, raw_len, wf) != raw_len)
                    write_ok = 0;
            }
        }
    }
    free(old_buf);

    /* Append any modified keys that were missing from the file */
    const char *eol = use_crlf ? "\r\n" : "\n";
    size_t eol_len = use_crlf ? 2u : 1u;
    for (int i = 0; i < nitems && write_ok; i++) {
        if (seen_mask & (1u << (unsigned)i)) continue;
        if (items[i].val_idx == items[i].orig_idx) continue;
        if (!saw_trailing_nl) {
            if (fwrite(eol, 1, eol_len, wf) != eol_len) { write_ok = 0; break; }
            saw_trailing_nl = 1;
        }
        const char *val = items[i].opts[items[i].val_idx];
        char out_line[160];
        int n = snprintf(out_line, sizeof out_line, "%s = %s%s", items[i].key, val ? val : "0", eol);
        if (n <= 0 || n >= (int)sizeof out_line || fwrite(out_line, 1, (size_t)n, wf) != (size_t)n)
            write_ok = 0;
    }

    if (fflush(wf) != 0) write_ok = 0;
#ifndef FP_PHONE
    if (ferror(wf)) write_ok = 0;
#endif
    if (fclose(wf) != 0) write_ok = 0;

    if (!write_ok) {
        plat_file_remove(tmp_path);
        return 0;
    }

    /* Crash-safe replacement: try direct atomic rename first (POSIX);
     * on FAT (where target must not exist), move cfg -> bak, tmp -> cfg,
     * rolling back bak -> cfg if the second move fails, then remove bak. */
    if (plat_file_rename(tmp_path, cfg_path) != 0) {
        int backed_up = 0;
        if (existed) {
            plat_file_remove(bak_path);
            if (plat_file_rename(cfg_path, bak_path) != 0) {
                plat_file_remove(tmp_path);
                return 0;
            }
            backed_up = 1;
        }
        if (plat_file_rename(tmp_path, cfg_path) != 0) {
            if (backed_up) plat_file_rename(bak_path, cfg_path);
            return 0;
        }
        if (backed_up) plat_file_remove(bak_path);
    }
    return 1;
}

#ifdef FP_PHONE
#define C_BG      0x0000
#define C_HDR_BG  0x0862
#define C_TITLE   0xFFFF
#define C_MUTED   0x9CF3
#define C_TEXT    0xDEFB
#define C_SEL_BG  0x1A93
#define C_SEL_FG  0xFFFF
#define C_ACCENT  0x3E7F
#define C_DIV     0x10A2
#define C_TRACK   0x2124
#define C_GREEN   0x2FE8
#define C_ON_BG   0x1426
#define C_OFF_BG  0x2124
#define C_DANGER  0xF800

#define CFG_HDR_H   18
#define CFG_FOOT_H  17
#define CFG_PAD     3
#define CFG_ROW_H   15
#define CFG_LIST_Y0 (CFG_HDR_H + CFG_PAD)
#define CFG_LIST_H  (fp_menu_h - CFG_LIST_Y0 - CFG_FOOT_H - 1)
#define CFG_ROWS    (CFG_LIST_H / CFG_ROW_H > 0 ? CFG_LIST_H / CFG_ROW_H : 1)

static int is_active_val(const char *v) {
    return v && strcmp(v, "0") != 0 && strcmp(v, "off") != 0;
}

static void draw_settings(const MenuCfgItem *items, int n, int sel, int top, const char *status, uint16_t status_col) {
    int rows = CFG_ROWS;
    int has_scroll = (n > rows);
    int list_w = has_scroll ? (fp_menu_w - 6) : (fp_menu_w - 2);
    int ty_off = (CFG_ROW_H - fp_sans_height()) / 2;
    int hdr_ty = (CFG_HDR_H - 1 - fp_sans_height()) / 2;
    int foot_y = fp_menu_h - CFG_FOOT_H;
    int foot_ty = foot_y + (CFG_FOOT_H - fp_sans_height()) / 2;
    char buf[32];

    if (ty_off < 0) ty_off = 0;
    if (hdr_ty < 0) hdr_ty = 0;

    fp_fill_rect(0, 0, fp_menu_w, fp_menu_h, C_BG);

    fp_fill_rect(0, 0, fp_menu_w, CFG_HDR_H - 1, C_HDR_BG);
    fp_fill_rect(0, CFG_HDR_H - 1, fp_menu_w, 1, C_GREEN);
    fp_sans_text(5, hdr_ty, "Settings", C_GREEN, 1);
    snprintf(buf, sizeof buf, "%d/%d", sel + 1, n);
    fp_sans_text_r(fp_menu_w - 5, hdr_ty, buf, C_MUTED, 0);

    for (int i = 0; i < rows; i++) {
        int idx = top + i;
        if (idx >= n) break;
        const MenuCfgItem *it = &items[idx];
        const char *val = it->opts[it->val_idx];
        int active = is_active_val(val);
        int y = CFG_LIST_Y0 + i * CFG_ROW_H;
        int vw = fp_sans_width(val, 1);
        int pill_w = vw + 10;
        if (pill_w < 22) pill_w = 22;
        int pill_x = list_w - pill_w - 3;
        int pill_y = y + 1;
        int pill_h = CFG_ROW_H - 3;
        int label_max = pill_x - 10;

        if (idx == sel) {
            fp_fill_rrect(2, y, list_w - 1, CFG_ROW_H - 1, C_SEL_BG);
            fp_fill_rect(2, y + 2, 2, CFG_ROW_H - 5, C_GREEN);
            fp_sans_text_clip(8, y + ty_off, label_max, it->label, C_SEL_FG, 1);
        } else {
            fp_sans_text_clip(8, y + ty_off, label_max, it->label, C_TEXT, 0);
            if (i + 1 < rows && idx + 1 < n && idx + 1 != sel)
                fp_fill_rect(8, y + CFG_ROW_H - 1, list_w - 10, 1, C_DIV);
        }

        fp_fill_rrect(pill_x, pill_y, pill_w, pill_h, active ? C_ON_BG : C_OFF_BG);
        fp_sans_text(pill_x + (pill_w - vw) / 2, y + ty_off, val, active ? C_GREEN : C_MUTED, 1);
    }

    if (has_scroll) {
        int track_y = CFG_LIST_Y0 + 1;
        int track_h = rows * CFG_ROW_H - 2;
        int max_top = n - rows;
        int thumb_h = (track_h * rows) / n;
        if (thumb_h < 10) thumb_h = 10;
        int thumb_y = track_y + ((track_h - thumb_h) * top) / max_top;
        fp_fill_rect(fp_menu_w - 3, track_y, 2, track_h, C_TRACK);
        fp_fill_rect(fp_menu_w - 3, thumb_y, 2, thumb_h, C_GREEN);
    }

    fp_fill_rect(0, foot_y, fp_menu_w, 1, C_TRACK);
    fp_fill_rect(0, foot_y + 1, fp_menu_w, CFG_FOOT_H - 1, C_HDR_BG);
    if (status && status[0]) {
        fp_sans_text(5, foot_ty, status, status_col, 1);
    } else if (menu_cfg_is_dirty(items, n)) {
        fp_sans_text(5, foot_ty, "Back: Save", C_GREEN, 0);
    } else {
        fp_sans_text(5, foot_ty, "OK:Toggle", C_MUTED, 0);
    }
    fp_sans_text_r(fp_menu_w - 5, foot_ty, "Back", C_MUTED, 0);
}

static void save_and_flash(MenuCfgItem *items, int n, int sel, int top) {
    if (!menu_cfg_is_dirty(items, n)) return;
    int ok = menu_cfg_save_atomic(CFG_PATH_MAIN, CFG_PATH_TMP, items, n);
    if (ok) fpjvm_cfg_reload();
    draw_settings(items, n, sel, top, ok ? "SAVED" : "SAVE ERR", ok ? C_GREEN : C_DANGER);
    fp_lcd_flush();
    fp_lcd_wait();
    fp_sleep_ms(650);
}

void fp_settings_run(void) {
    MenuCfgItem items[12];
    int n = menu_cfg_init_items(items, 12);
    menu_cfg_load(CFG_PATH_MAIN, items, n);

    int sel = 0, top = 0, redraw = 1;
    int pb_prev = plat_decline_pressed();
    int pb_armed = !pb_prev;

    for (;;) {
        if (redraw) {
            int max_top = n - CFG_ROWS;
            if (max_top < 0) max_top = 0;
            if (sel < top) top = sel;
            if (sel >= top + CFG_ROWS) top = sel - CFG_ROWS + 1;
            if (top > max_top) top = max_top;
            if (top < 0) top = 0;
            draw_settings(items, n, sel, top, NULL, C_MUTED);
            fp_lcd_flush();
            fp_lcd_wait();
            redraw = 0;
        }

        fp_key_t k; int pressed;
        while (fp_key_event(&k, &pressed)) {
            if (!pressed) continue;
            switch (k) {
            case KP_UP: case KP_2:
                sel = (sel - 1 + n) % n;
                redraw = 1;
                break;
            case KP_DOWN: case KP_8:
                sel = (sel + 1) % n;
                redraw = 1;
                break;
            case KP_LEFT: case KP_4:
                items[sel].val_idx = (items[sel].val_idx - 1 + items[sel].nopts) % items[sel].nopts;
                redraw = 1;
                break;
            case KP_RIGHT: case KP_6: case KP_CENTER: case KP_5: case KP_SOFT1:
                items[sel].val_idx = (items[sel].val_idx + 1) % items[sel].nopts;
                redraw = 1;
                break;
            case KP_SOFT2:
                save_and_flash(items, n, sel, top);
                return;
            default:
                break;
            }
        }

        int pb = plat_decline_pressed();
        if (!pb) pb_armed = 1;
        else if (pb_armed && !pb_prev) {
            save_and_flash(items, n, sel, top);
            return;
        }
        pb_prev = pb;

        fp_sleep_ms(16);
    }
}
#else
void fp_settings_run(void) {}
#endif
