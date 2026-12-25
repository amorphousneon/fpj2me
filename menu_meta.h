/*
 * fpj2me unified — menu_meta.h : JAR/JAD manifest title & icon path parser
 * plus tiny 12x12 RGB565 icon extraction for fp_menu.
 */
#ifndef FPJ2ME_MENU_META_H
#define FPJ2ME_MENU_META_H

#include <stdint.h>

#define MENU_ICON_SZ 12

/* Parse MIDlet-Name and MIDlet-Icon (falling back to MIDlet-1:) from a
 * sidecar .jad/.JAD file or META-INF/MANIFEST.MF inside jar_path.
 * Handles RFC-style folded continuation lines (leading single space) and
 * strips trailing CR/LF. Always closes every temporary FILE* before returning.
 *
 * Returns 1 if at least a title or icon path was extracted, 0 otherwise. */
int menu_meta_read(const char *jar_path,
                   char *title_out, int title_sz,
                   char *icon_out, int icon_sz);

/* Parse raw manifest/JAD text buffer directly (exposed for host unit tests). */
int menu_meta_parse_buf(const char *buf, uint32_t len,
                        char *title_out, int title_sz,
                        char *icon_out, int icon_sz);

/* Extract icon_path from jar_path and decode it to a tiny sz x sz RGB565
 * bitmap + alpha bitmask (bit x of out_mask[y] = opaque pixel).
 * Always closes the JAR FILE* before returning.
 * Returns 1 on success, 0 on missing/invalid/oversized/OOM. */
int menu_meta_load_icon(const char *jar_path, const char *icon_path,
                        uint16_t *out_rgb, uint16_t *out_mask, int sz);

#endif /* FPJ2ME_MENU_META_H */
