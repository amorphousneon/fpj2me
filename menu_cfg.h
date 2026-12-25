/*
 * fpj2me unified — menu_cfg.h : live fpjvm.cfg settings submenu with
 * format-preserving atomic write & immediate runtime reload.
 */
#ifndef FPJ2ME_MENU_CFG_H
#define FPJ2ME_MENU_CFG_H

#define CFG_PATH_MAIN "/fpbin/fpjvm.cfg"
#define CFG_PATH_TMP  "/fpbin/fpjvm.tmp"
#define CFG_PATH_BAK  "/fpbin/fpjvm.bak"

#define MENU_CFG_MAX_OPTS 4

typedef struct {
    const char *key;
    const char *label;
    const char *opts[MENU_CFG_MAX_OPTS];
    int nopts;
    int val_idx;
    int orig_idx;
} MenuCfgItem;

/* Initialize the default table of editable fpjvm.cfg settings. */
int menu_cfg_init_items(MenuCfgItem *items, int max_items);

/* Load matching key = value entries from path into items[].
 * Unmatched/missing keys keep their defaults. Always closes FILE*. */
int menu_cfg_load(const char *path, MenuCfgItem *items, int nitems);

/* Format-preserving write: writes existing comments/blank lines/unknown keys
 * verbatim, updates matching keys in place, appends modified missing keys,
 * writes to tmp_path, flushes & closes, then atomically replaces cfg_path.
 * Returns 1 on success, 0 on error (original cfg_path untouched). */
int menu_cfg_save_atomic(const char *cfg_path, const char *tmp_path,
                         const MenuCfgItem *items, int nitems);

/* Returns 1 if any item differs from its loaded value, else 0. */
int menu_cfg_is_dirty(const MenuCfgItem *items, int nitems);

/* Interactive Settings submenu launched from fp_menu. */
void fp_settings_run(void);

#endif /* FPJ2ME_MENU_CFG_H */
