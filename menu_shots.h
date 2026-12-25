/*
 * fpj2me unified — menu_shots.h : streaming 24-bit BMP screenshot viewer
 * for /fpbin/shots/ (zero full-frame allocation).
 */
#ifndef FPJ2ME_MENU_SHOTS_H
#define FPJ2ME_MENU_SHOTS_H

#include <stdint.h>

#define SHOTS_DIR      "/fpbin/shots"
#define SHOTS_MAX      64
#define SHOTS_NAME_MAX 64

/* Validate a 54-byte BMP header (uncompressed 24-bit BI_RGB).
 * Supports both bottom-up (h > 0) and top-down (h < 0) images.
 * Returns 1 if valid, 0 otherwise. */
int bmp_header_parse(const uint8_t hdr[54],
                     int *w_out, int *h_out, int *top_down_out,
                     uint32_t *data_off_out, uint32_t *row_stride_out);

/* Stream-decode one 24-bit uncompressed BMP directly into fb (RGB565),
 * reading a single padded BGR888 row at a time. Always closes FILE*.
 * Returns 1 on success, 0 on missing/corrupt/unsupported/OOM. */
int bmp_stream_draw(const char *path, uint16_t *fb, int fb_w, int fb_h);

/* Scan a directory for *.bmp files (case-insensitive, newest-first).
 * On host unit tests, scans dir_path via POSIX dirent; on phone uses microfat. */
int bmp_scan_dir(const char *dir_path, char names[][SHOTS_NAME_MAX], int max_n);

/* Interactive screenshot viewer submenu launched from fp_menu. */
void fp_shots_viewer_run(void);

#endif /* FPJ2ME_MENU_SHOTS_H */
