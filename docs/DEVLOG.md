<div align="center">

# fpj2me — Engineering Devlog

**Bare-metal CLDC 1.1 / MIDP 2.0 + M3G/M3D + Jazelle DBX runtime on unmodified and VANILLA [FPDoom](https://github.com/ilyakurdyukov/fpdoom) (SC6531E)**

`itel it2163` · `ARM926EJ-S @ 208 MHz` · `ARMv5TE (soft-float)` · `4 MB PSRAM` · `128×160 RGB565` · `FAT32 microSD`

</div>

---

## Snapshot

| Artifact | Size | SHA-256 |
| --- | --- | --- |
| `fpj2me.bin` | `366,140 B` (`358K`) | `c4b3a9775640f4c80687776bc5a676bca55a5ee773311459c8c8706b335d36fd` |
| `fpjvm_rt.jar` | `226K` | `1958f3a3d124c903a9117b4ad3ec0d54ca53c35ce0f8de2c7fe1dead1c974fe7` |
| `usbcast.jar` | `4.2K` | `fecb4791ef104c09fb703b07e736dba364fa5292a8a4c9046538c23152c3dc5b` |

### Latest Size & `.bss` Trim (`2026-12-24 (17)`)

| Metric | Before | After | Delta |
| --- | --- | --- | --- |
| `part2 .text` | `365,745 B` | `337,981 B` | **−27,764 B (−7.6%)** |
| `part2 .bss` | `279,436 B` | `122,964 B` | **−156,472 B (−56.0%)** |
| `fpj2me.bin` | `392,776 B` | `365,236 B` | **−27,540 B (−7.0%)** |

> **Core invariant:** Every feature and fix lives inside `fpdoom/fpj2me/`. Upstream `fpdoom/` stays untouched (`git -C .. status --short` → `?? fpj2me/`).

---

## Timeline Index

| Date | Entry | Summary |
| --- | --- | --- |
| `2026-12-25` | [**(18) `fp_menu` Screenshots & README**](#2026-12-25--18-fp_menu-screenshots--readme-revamp) | Shared streaming BMP writer, `* + #` → `0` menu capture, `-DNO_SYS_OVERLAY`, README rewrite |
| `2026-12-24` | [**(17) Release-Size & `.bss` PSRAM Trims**](#2026-12-24--17-release-size--bss-psram-trims) | `WITH_*` diagnostic gates, lazy `jz_meth`/`jz_stat`, stripped `default_cfg`, shared M3D caches |
| `2026-12-24` | [**(16) Full Codebase Audit — Wave 2**](#2026-12-24--16-full-codebase-audit--wave-2-34-medium--21-low) | 34 MEDIUM + 21 LOW fixes across platform, menu, VM, graphics, JPEG, M3G, Jazelle, Java RT |
| `2026-12-24` | [**(15) Full Codebase Audit — Wave 1**](#2026-12-24--15-full-codebase-audit--wave-1-12-critical--25-high) | 12 CRITICAL + 25 HIGH fixes (GC zeroing, crash-safe config swap, FAT flush order, bounds) |
| `2026-12-24` | [**(14) Optimizations, Overlay & Submenus**](#2026-12-24--14-optimizations-overlay-menu-tools--audio-stubs) | 1:1 `memcpy` blit, USB header fast-path, live FPS/BMP overlay, titles/icons/marquee, Viewer & Settings |
| `2026-12-23` | [**(13) Modular Runtime, AC2/AC3/AC-Reve & Relaunch**](#2026-12-23--13-modular-runtime-ac2ac3ac-reve-relaunch--usbcast) | Upstream-clean architecture, `TWO_STAGE=1` relaunch hang fix, UsbCast ACK fix, Sans `fp_menu` |
| `2026-11-25` | [**(12) Full-Speed USB Bulk Streaming**](#2026-11-25--12-full-speed-usb-bulk-streaming) | `0.1–0.2 fps` → `12–20 fps` via tight `usb_fill()` spin + PipeWire `leaky=downstream` |
| `2026-11-25` | [**(11) Cold-Boot USB Enumeration**](#2026-11-25--11-cold-boot-usb-enumeration) | SC6531E AHB/GR/LDO_USB bring-up + idle EP0 pumping (`1782:4d00` from sdboot) |
| `2026-11-25` | [**(10) USB Screen Casting**](#2026-11-25--10-usb-screen-casting-usbcast) | `comm:usb` GCF pipe, `FPJ2` ACK-paced protocol, `DirectGraphics.drawPixels` fast blit |
| `2026-11-25` | [**(9) Complete `java.lang.Math` & Exceptions**](#2026-11-25--9-complete-javalangmath--exception-stubs) | 20 Math overloads (no `libm`), exception ctors, parametric arcs, `Wild West Guns` boot |
| `2026-11-25` | [**(8) CLDC 1.1 / Java 5 Wrapper Boxing**](#2026-11-25--8-cldc-11--java-5-wrapper-boxing) | Full wrappers, `handle_rebind()` for `new String(...)`, `String.valueOf(int)` digit fix |
| `2026-11-25` | [**(7) Stock-FPDoom LCD Refresh Flow**](#2026-11-25--7-stock-fpdoom-lcd-refresh-flow) | Default no-re-pin + raw LCDC end-of-capture wait; opt-in `-- --gram-repin` |
| `2026-11-25` | [**(6) 544-Word Toroidal Wrap Fix**](#2026-11-25--6-544-word-toroidal-wrap-fix) | `TX_END` IRQ retirement gate before SPI commands |
| `2026-11-25` | [**(5) Bus-Idle Drain & Portrait D-Pad**](#2026-11-25--5-bus-idle-drain--portrait-d-pad) | Hardware FIFO drain, `fpj_key_rotate()` clears `--rotate` keypad bits |
| `2026-11-25` | [**(4) Native `128×160` Portrait Scanout**](#2026-11-25--4-native-128x160-portrait-scanout) | Undo `--rotate 3` MADCTL/CASET/RASET swap in `lcd_appinit()` |
| `2026-11-25` | [**(3) AC1 End-to-End (JSR-118 Conformance)**](#2026-11-25--3-ac1-end-to-end-jsr-118-conformance) | `setClip` replace, opaque black `0x0001`, white mutable images, signed key queue, `yield()` |
| `2026-11-25` | [**(2) AC1 Splash Slow-Motion Fix**](#2026-11-25--2-ac1-splash-slow-motion-fix) | Nokia `Sound.getState() == 1`, per-class `cp_cache` (4.7×), flush-only diag overlay |
| `2026-11-25` | [**(1) AC1 Post-Splash NPE Loop**](#2026-11-25--1-ac1-post-splash-npe-loop-jad--igp) | Sibling `.jad` loader, RFC-822 unfolding, Gameloft `IGP-*`/`URL-*` non-null fallbacks |
| `2026-11-24` | [**Early Bring-Up (M0–M1.5)**](#2026-11-24--early-bring-up-m0m15) | `<clinit>`, `lcmp`, modified UTF-8, real exceptions, iterative GC/loader, 36 KB stack fix |

---

## December 2026 — Unified Runtime & Hardening

### 2026-12-25 · (18) `fp_menu` Screenshots & README Revamp

Reused the existing streaming BMP encoder inside `fp_menu`, added `-DNO_SYS_OVERLAY` to prevent collisions with `fpdoom/syscode.c`, and rewrote `README.md` as a project reference.

- **Shared streaming BMP writer** (`lcdui.c`, `platform.h`): Extracted `diag_save_next_shot(fb, pw, ph, clean_strip, strip_y0, strip_h, &idx)` so both in-game and menu screenshots share one path: `plat_mkdir("/fpbin/shots")`, sequential `shot_%04d.bmp` probing with `fopen("rb")` (never overwrites), and bottom-up BGR888 row streaming through a single `plat_can_alloc()`-guarded row buffer (zero 61 KB full-frame alloc).
- **Zero-leak `fp_menu` overlay** (`fp_menu.c`): Added `MenuOverlay` with `* + #` toggle (`star_ms != 0` guard prevents `#` alone within 600 ms of boot from toggling; `pound_swallow` drops the matching release). Before painting the `0:SHOT  *+#:OFF` banner, `menu_ov_capture()` snapshots the bottom `MENU_OV_H = 17` clean rows into `ov.strip`. Key `0` writes the clean shot and flashes `BMP OK` / `BMP ERR` for `2000 ms`. `menu_ov_free()` releases `ov.strip` on toggle-off (after restoring), submenu entry, and every return path of `fp_menu_run()`.
- **Hygiene** (`Makefile`, `lcdui.c`, `main.c`): Added `-DNO_SYS_OVERLAY` to `CFLAGS`, removed unused `stride` (`lcdui.c:487`), and silenced `benchkb` under `!WITH_BENCH` (`main.c`).
- **Verification:** `test_features` (`fd=6`, ASan+UBSan+LSan) and `test_next_shot.c` (sequential non-overwrite after resetting `idx=0`, clean strip verified `BGR=0,255,0` instead of overlay `0xFFFF`).
- **Artifact:** `fpj2me.bin` `366,140 B` (`358K`), SHA-256 `c4b3a9775640f4c80687776bc5a676bca55a5ee773311459c8c8706b335d36fd`.

---

### 2026-12-24 · (17) Release-Size & `.bss` PSRAM Trims

Cut **156 KB** of static `.bss` and **27.5 KB** of binary size without deleting any diagnostic capability.

- **Diagnostic gates** (`Makefile`, `main.c`, `m3g.c`, `lcdui.c`): Added `WITH_DRAWTEST?=0`, `WITH_JZPROBE?=0`, `WITH_BENCH?=0`, and `WITH_DUMP_POLY?=0` (re-enable anytime with `make WITH_*=1`).
  - `WITH_DRAWTEST`: gates `draw_test()` and `pat[160*120]` (`38,400 B` `.bss`).
  - `WITH_JZPROBE`: excludes `jzprobe.c` from `VM_SRCS` (`8,868 B` `.text`).
  - `WITH_BENCH`: gates `bsink`/`bench_core`/`mem_test`/`swap_test`/`fp_bench` (`6,844 B` `.text`).
  - `WITH_DUMP_POLY`: gates `dp_ring[96]` (`28,032 B` `.bss`) with inline no-op stubs and `int gfx_dump_poly = 0;`.
- **Lazy Jazelle tables** (`jz.c`, `jz_asm.s`, `vm.h`, `host_main.c`): Changed `jz_meth` / `jz_stat` from `64 KB` static `.bss` arrays to `Method **` / `uint32_t **` allocated on demand by `jz_alloc_tables()` (guarded with `plat_can_alloc()`, falling back cleanly to `jazelle = off` on OOM) and freed in `jz_shutdown()`. Updated `jz_qgs` / `jz_qps` in `jz_asm.s`:
  ```armasm
  ldr r2, =jz_stat
  ldr r2, [r2]
  ldr r2, [r2, r1, lsl #2]
  ```
- **Embedded `default_cfg[]` trim** (`main.c`): Stripped `#` comments and blank lines while keeping every `key = val` line identical.
- **Shared M3D triangle caches** (`m3g.c`): Verified `m3d_drawtris_impl` (float) and `m3d_drawtris_i_impl` (int) are non-reentrant leaf calls, then merged `45,056 B` of duplicate caches into a single `union { m3dv f[256]; m3dvi i[256]; } m3d_cache` (`12,288 B`), `m3d_pcache[256]` (`13,312 B`), and shared stamps invalidated by `m3d_cache_begin(mode)` on mode switch, wrap, and `m3g_reset()`.
- **Top `.bss` symbols after trim:** `intern_tab` (`32,768`), `m3d_pcache` (`13,312`), `m3d_cache` (`12,288`), `ml` (`9,732`), `icon_cache` (`5,120`).
- **Verification:** Debug build (`WITH_*=1`) compiles clean; full host test suite + ASan/UBSan/LSan + `usbcast_host.py --selftest` pass.

---

### 2026-12-24 · (16) Full Codebase Audit — Wave 2 (34 MEDIUM + 21 LOW)

Resolved all remaining MEDIUM and LOW findings from the full audit while keeping `fpdoom/` strictly untouched.

<details>
<summary><b>Platform & Menu fixes</b></summary>

- `main.c`: Added `static volatile int fatal_shown` to eliminate double `wait_key_sd()` and preserve direct `return 1` console errors; added `ends_with_ext_ci()` for `.JAR` case-insensitive data dir / `.jad` lookup; `vm_reset_all()` restores `vm_platform = cfg.platform`; post-`--` arg loop accepts `-jar`/`-cfg`/`-cp`.
- `menu_cfg.c`: Rewrites matched config lines **only** when `val_idx != orig_idx` (preserves unrecognized custom values verbatim); detects `use_crlf` to preserve CRLF/LF on append; guards `malloc()` with `plat_can_alloc()`.
- `fp_menu.c`: Added `drain_keys()` (up to 64 events) after submenu return so buffered `KP_SOFT2` cannot exit `fpj2me`; raised `MENU_NAME_MAX` (`48`) and `MENU_ICON_PATH_MAX` (`64`); fixed ASCII sort (`(*a | 32)` broke `'_'`); kept `Image Viewer` & `Settings` accessible with zero JARs; moved `fp_lcd_flush()`/`wait()` inside `if (redraw)` (kills 100 Hz idle flush).
- `menu_shots.h/.c`: Raised `SHOTS_NAME_MAX` to `64`, fixed `cmp_desc()` to `A-Z → a-z`, guarded row `malloc()` with `plat_can_alloc()`.
- `fp_font.c`: `fp_sans_text_clip()` draws at most one `.` when `max_w < ell_w`.
- `fp_platform.c`: `keytrn[1][i] = keymap[i] ? (keymap[i] | 1u<<15) : 0` (no spurious `0x8000`); added `_Static_assert` on `fatdata_t` offsets (`csize == 48`, `flags == 50` under `FAT_WRITE=1`).
- `menu_meta.c` / `Makefile`: `try_read_jad()` checks case-insensitive `.jar` suffix before replacing last 4 chars; removed unused `check` from `.PHONY`.

</details>

<details>
<summary><b>Core VM fixes</b></summary>

- `interp.c`: Catch loop refreshes `ec = CLS(vm.exc)` if `resolve_class()` throws a new exception; `newInstance` checks only target class's own non-static `<init>()V` (no super walk); `resolve_class()` wraps `NoClassDefFoundError` in `if (!vm.exc)` to preserve `OutOfMemoryError`; rooted `jtr_exc` via `gc_mark_word()`; `<clinit>` block failure clears `blocked_on`/`wake_ms`; added `TICK()` on backward `tableswitch`/`lookupswitch`/`goto_w`; `find_impl()` excludes `ACC_PRIVATE`; quickening gates both `jz_hw[0xb4] && jz_hw[0xe0]` (and `0xb5`/`0xe1`).
- `natives.c`: `n_ps_write()` overflow + `plat_can_alloc()` guard; `diag_pump_keys()` called in `usb_fill()` partial-RX at ~16 ms even when `nthreads_alive == 1`; `i_bn_xform()` checks `ifld() < 0`; `n_cls_forName()` preserves pending OOM.
- `res.c`: Checked `fseek() == 0`, `ftell() >= 0`, `n <= UINT32_MAX - 64u`, `coff <= size && csz <= size - coff`, and 64-bit `doff <= INT32_MAX`.
- `thread.c`: `n_wait()` throws `IllegalArgumentException` for `ms < 0` before releasing monitor; `mon_try_enter()` guards recursion count `(w & 0xffffffu) >= 0xffffffu`.
- `mem.c`: Promoted `gc_oom_n` to file-scope and reset `gc_oom_n`, `pf_gc_ms`, `pf_gc_n` in `mem_reset()`.

</details>

<details>
<summary><b>Graphics, JPEG, M3G & Jazelle fixes</b></summary>

- `lcdui.c`: `present_core2()` guards `fw/fh/sw/sh <= 0` and `srclen < sw*sh`, clamps `dw/dh >= 1`, restores `diag_clean_strip` before blit so borders stay clean; `diag_star_ms != 0` and `diag_pound_swallow` consume `#` down+up completing `* + #`; `g_poly()` validates bounds before `dp_add()`; `png_zlib_check()` validates `CMF/FLG/FDICT` and passes `zp - 6` (strips Adler-32); `sw_out()` 64-bit overflow + `fseek()` checks; `g_fsWrite()` checks `fclose()`; `len > n - off` in `g_text`/`g_stringWidth`; `ALEN(a[3]) >= 3` in `g_pngInfo`; `int64_t` math in `g_tri2`/`g_getRGB`; `g_drawRGB` throws `AIOOBE` on visible OOB source pixel; `gfx_swap_reset()` resets `swap_path`, sizes, `gfx_scale_mode`, `fs_83`, and `diag_pound_swallow`.
- `jpeg.c`: `Jpg.q` → `uint16_t`; clamped DC pred `[-32768, 32767]` and dequantized coeff in `int64_t` `[-2047, 2047]`; restart-marker loop fails instead of returning `ok=1` on EOF; SOS requires `Ss==0, Se==63, AhAl==0`.
- `m3g.c`: Per-malloc `plat_can_alloc()` in `n3_lrbind()`; combined vertex scratch alloc in `n3_render_body()`; `ush >= 31` shift guard in `draw_span()`; overflow-safe `project()` / `clip_plane()`; bounds in `n3_bg()`, `i2d_cv()`, `m3d_dpx()`, `g_rot()`, `g_kmix()`, `g_kfs()`; reset `pcf`/`npcf` and `C_*` scalars in `m3g_reset()`.
- `jz.c` / `jz_asm.s` / `jzprobe.c`: `jz_exclude("b4"/"b5")` disables `0xe0`/`0xe1`; `jzh_invoke()` bounds/NULL/`vindex` checks; `jz_shutdown()` clears `ctx.table`, `jz_state`, `jz_len`; replaced all 5 `bxj lr` sites with `adr r12, jz_unavail; bxj r12`; widened `jzprobe.c` ns math to `uint64_t`.

</details>

<details>
<summary><b>Java RT, UsbCast & host runner fixes</b></summary>

- `String.java`: `indexOf(s, from)` when `from >= count`; bounds checks on `byte[]` ctors/`getChars`; UTF-8 decoder consumes dangling continuation bytes (`0x80..0xbf`) so truncated 3-byte EOF emits one `'?'`.
- `Float.java` / `Math.java`: `Float.compare()` orders `NaN > +0.0f > -0.0f`; `Math.min/max` propagate NaN and distinguish `±0.0`; `Math.round(0.49999997f) == 0`.
- `RecordStore.java`: Validation in load/add/set/get/delete; `listRecordStores()` backed by `storeNames` Vector; defensive copy in `enumerateRecords()`; advance `Enum.pos` after `getRecord()`.
- `UsbCast.java`: `stop()` closes `conn`; re-checks `closed` after `Connector.open()`; `synchronized (img)` around draw calls; sends `'Q'` only when `closed == true`.
- `Calendar.java` / `Timer.java`: Dirty flag + `TimeZone` rawOffset on `Calendar.set()`; `Timer` uses earliest-due task, `now + period` (no catch-up bursts), and `wait(ms)` woken by `notify()`.
- `Display.java` / `Canvas.java` / `List.java` / `TextBox.java` / `Font.java`: Bounded 4-key / 4-`callSerially` drain per tick; `-7` reaches `keyPressed()` with 1 command non-fullscreen; `List.delete()` shifts `chk[]`; `TextBox` empty-substring guard; `Font` arg validation.
- `InputStreamReader.java` / `TiledLayer.java` / `Sprite.java` / `Inflate.java` / `DirectUtils.java` / `M3D.java` / `Manager.java` / `host_main.c`: UTF-8 truncation/bounds, `off + len` overflow fixes across IO/Graphics/Image/Image2D, `Image.createImage(Image)` restores swapped pixels via `src.px()`, `Inflate` zlib header + 4-byte trailer strip, `host_main.c` rejects non-positive heap/meta and chunks `usleep()`.

</details>

- **Artifacts (Wave 2):** `fpj2me.bin` `384K` (`64b2c0c4...`), `fpjvm_rt.jar` `226K` (`8c08dfe6...`), `usbcast.jar` `4.2K` (`80ff4372...`).

---

### 2026-12-24 · (15) Full Codebase Audit — Wave 1 (12 CRITICAL + 25 HIGH)

Completed a full read-only audit of all C/H/ASM/Makefile/compat/usb/rt sources and resolved all **12 CRITICAL** and **25 HIGH** `fpj2me/` findings (upstream `fpdoom/usbio.c` skipped).

**CRITICAL Fixes (Root Cause → Fix):**

1. **`mem.c` `meta_grow()`**: Reused freed Java heap tail without zeroing → `memset(meta_ptr, 0, chunk);` immediately after assignment.
2. **`menu_cfg.c` `menu_cfg_save_atomic()`**: On `>16 KB` / `fseek` / OOM / short `fread`, wrote only modified keys over `cfg` → track `existed = (rf != NULL)`; require `sz <= 16384`, `plat_can_alloc()`, non-NULL `malloc`, exact `fread() == sz`, else abort untouched.
3. **`menu_cfg.c` crash-safe swap**: Delete-before-rename risked losing `cfg` on battery pull → direct rename first, else `cfg → bak`, `tmp → cfg` (rollback `bak → cfg` on error), delete `bak`; `recover_cfg_if_missing()` restores `bak → cfg` on boot.
4. **`compat/microfat.c` `fat_move_entry()`**: Flushed dir entry (`buf1`) before FAT chain (`buf2`) → `fat_flush_buf2(fatdata)` right after `fat_create_name()`.
5. **`main.c` auto heap sizing**: `size_t` underflow bypassed OOM check and subtracted `64` instead of `64u << 10` → reject negative values, fix shift, guard `meta >= avail || avail - meta <= reserve`, cap auto meta with 256 KB heap floor.
6. **`fpmath.c` `fp_strtod()`**: Early break on `0`/`INF` left `n > 22` indexing past `p10[23]`, `memcmp("Infinity", 8)` over-read → return `±0.0`/`±INF` inside loop with short-circuit char checks.
7. **`loader.c` `parse_class()`**: Unchecked `CP_UTF8` and `Code` copy; `code_len + 1` wrapped at `UINT32_MAX` → bounds-check before alloc/copy and reject `UINT32_MAX`.
8. **`loader.c` `class_array_by_name()`**: `strlen(e) - 2` underflowed on `"[L"` → require `elen >= 3 && e[elen-1] == ';' && elen - 2 < sizeof tmp`.
9. **`natives.c` `n_usb_read/write()`**: Signed `off + len > alen` wrapped → `off < 0 || len < 0 || len > alen - off`.
10. **`lcdui.c` `g_getRGB()` / `Image.java`**: Overflowable `x+w`/`y+h` and unchecked source index → `w > this.w - x || h > this.h - y` and `int64_t` `max_s` check in C.
11. **`jzprobe.c` `survey()`**: `code[1]=0; code[2]=4;` encoded slot `1024` (4 KB OOB) → `code[1]=4; code[2]=0;` (slot `4`).
12. **`lcdui.c` `sk_setup()` & `m3g.c` memory cluster**: Local `swk tmp` committed only after all `Image2D` field lookups pass (sets `swf_bad = 1` on error); `m3g_reset()` guards `free(...)` with `if (!g_jh_on)`; `m3d_rast()` resets `m3d_fixed = 0;`; added bounds checks in `m3d_drawtris*` and `n3_render_body()`.

<details>
<summary><b>25 HIGH fixes summary</b></summary>

- **`compat/microfat.c`**: Cross-cluster LFN delete steps to `next + csize - 1` with cycle guard; `fat_make_dir()` rolls back on error; `fat_move_entry()` rejects `.`/`..`/descendant moves and handles case-only renames; `fat_flush_buf1/2()` keep dirty flag on write failure.
- **`fp_platform.c`**: Bounded SPI/LCM waits (`FPJ_RETIRE_MS = 150u`); `sys_lcd_write()` calls `fpj_spi_retire_frame()`; `plat_file_rename()` handles `'\\'` and `NULL`; `fp_usb_init()` guards SC6531E regs with `_chip == 1`; `fp_usb_reset()` drains `usb_buf`; `fpj_usb_pump()` uses 64 B peek ring so EP0 stays serviced.
- **`main.c` / `res.c`**: `returns_twice`/`noreturn` attributes on `fpj_setjmp`/`fpj_longjmp`, `volatile` on `in_menu_mode`/`menu_exit_code`; `cfg_load()` max buffer raised `8 KB → 16 KB` with `.bak` recovery; `con_toggle()` swaps framebuffer / waits `refresh_busy` properly; `open_jar()` bounds/alloc checks; `inflate_core()` uses `Inf *s = sp` pointer (avoids >3.6 KB ARM stack frame).
- **`interp.c` / `thread.c` / `loader.c`**: 64-bit switch deltas & bounds; `newarray` validates `4..11`; `TS_JOIN` interrupt wakeup + `wake_ms = 0` + `<= 50 ms` sleep chunks; `cp_utf8`/`cp_class_name` tag/range checks.
- **`lcdui.c` / `jpeg.c` / `m3g.c` / `jz.c` / `jzprobe.c`**: `g_blit`/`g_blit565` bounds; `g_swapRead` removed destructive `"wb"` fallback; `fs_path` sanitization; `g_pollKey` skips `midp == 0` before `next_is_down`; host `0x0f`/`0x1b` 5000 ms Decline hold separated from `keypad_read_pb()`; PNG `ctype`/depth/overflow checks; `plat_can_alloc()` guards; aligned `n3_lrrelease()` stores; `n3_clear` NULL check; `jz_ready_end`, `jz_loop` `from` key, `jz_classify` excludes `jsr`/`ret`/`jsr_w`, `jzh_return` checks `vm.slice`/`vm.sw`, `jz_probe()` calls `jz_off()`.
- **Java RT & `UsbCast`**: Saturating long clip math in `LayerManager`/`Graphics`; M3G `Loader` bounds; `Integer`/`Character` radix `2..36`; exact 16-entry `TR_TAB` + `DRAW_LOCK` in `DirectUtils`; `GameCanvas` `keyLock`; synchronized `Display.setCurrent()` ordering `d.display` before `current`; injective hex escaping + rollback in `RecordStore`; split `"FPJ"` magic preserved in `UsbCast.readHeader()`; synchronized `StringBuffer`/`Vector`; `Graphics.copyArea()` bounds.

</details>

- **Artifacts (Wave 1):** `fpj2me.bin` `379K` (`734a75a1...`), `fpjvm_rt.jar` `224K` (`df3cf715...`), `usbcast.jar` `3.9K` (`d2a6da83...`).

---

### 2026-12-24 · (14) Optimizations, Overlay, Menu Tools & Audio Stubs

- **FPS & USB optimizations:** Reduced `plat_time_ms()` polling inside `TICK()` (avoids SC6531E timer retry loop on busy slices); `present_core2()` single-`memcpy` 1:1 unscaled path when `!rot && dw == sw && dh == sh && fw == sw && fh == sh && ox == 0 && oy == 0`; `UsbCast.java` reads 9-byte header directly when synced + supports `flags == 1` dirty-rect frames; `usbcast_host.py` bumped `ACK_TIMEOUT_MS` `150 → 1000`.
- **In-game `* + #` overlay (`lcdui.c`):** Live FPS (1 s window, no SD I/O), free Java heap (`H:`), largest free PSRAM block (`R:`), clean `0` key 128×160 24-bit BMP capture substituting `diag_clean_strip` (`BMP OK`/`BMP ERR` 2 s flash), and 5000 ms Decline hold force-exit (`DIAG_EXIT_HOLD_MS = 5000u`). Zero idle overhead when closed.
- **`fp_menu` titles & 12×12 icons (`menu_meta.c`, `lcdui.c`, `fp_menu.c`):** Parses sidecar `.jad` then `META-INF/MANIFEST.MF` (folded lines, BOM, CRLF, `MIDlet-Name` / `MIDlet-1` fallback, immediate `fclose()`). `gfx_png_decode_icon()` decodes PNG directly into 12×12 RGB565 + 1-bit mask (16-slot cache, 4×4 fallback dot).
- **Marquee (`fp_font.c`, `fp_menu.c`):** Clipped ping-pong horizontal scroll (`MQ_PAUSE_MS = 800u`, `MQ_MS_PER_PX = 33u`).
- **Zero-cost audio stubs (`Manager.java`, Nokia Sound):** Instant O(1) state transitions, never drains `InputStream`, cached empty arrays, zero buffers/threads.
- **Image Viewer (`menu_shots.c`):** Pinned green at slot 0; scans `/fpbin/shots/*.bmp` newest-first; row-by-row BGR888 → RGB565 streaming decode (zero 61 KB alloc); 3-tap delete (`0` → `0:DEL?` → `0:SURE DEL?` → delete).
- **Live Settings (`menu_cfg.c`):** Pinned green at slot 1; edits 10 `fpjvm.cfg` keys, preserves comments/inline `#`/unknown keys, writes via `fpjvm.tmp` + reload without reboot.

---

### 2026-12-23 · (13) Modular Runtime, AC2/AC3/AC-Reve, Relaunch & UsbCast

- **Architecture:** Self-contained CLDC 1.1 / MIDP 2.0 + M3G/M3D + Jazelle DBX runtime in `fpj2me/` with zero edits to upstream `fpdoom/` (`compat/microfat.c` LFN override with `_Static_assert` ABI checks, app-side `fat_mkdir()` / `sys_lcd_write()`, freestanding `fpj_jmp.s`, starter 4 MB PSRAM `fpjvm.cfg`, `THIRD_PARTY_NOTICES.md`).
- **AC2 / AC3 / AC: Revelations input & compatibility:** Added missing CLDC/Java 5 wrapper & radix overloads (`Integer.valueOf(String,int)`, `Long.parseLong`, `Byte.parseByte`, `decode()`, `getInteger()`); mapped `0x01 → -5` (`FIRE`); added unconditional 32-entry `keyq[]` pumping via `diag_pump_keys()`; added compact 3×5 `* + #` diagnostic banner (`K/Q/D/P/C/T/E`) + `err_log`/`key_log` config toggles.
  > **Root cause caught by `fpjvm_key.txt`:** `Display.uiThread` starved 12–22+ s inside `synchronized Display.paintNow()`. Fixed by moving `present(im)` outside the monitor lock, changing `while` → `if` in `Display.run()`, adding fair `mon_exit()` handoff (`vm.sw = 1`), and frame-synchronized `KEYUP` deferral.
- **Relaunch hang (`TWO_STAGE=1`):** LTO folded part2's `fpj_lcd_is_portrait()` to `0` because `lcd_appinit()` wrote part1's static `fpj_plan`, routing `con_draw()` to unbounded `sys_wait_refresh()` after Game 2's loading banner. Fixed with `fpj_plan_active()` deriving portrait state from shared `sys_data`, plus full state reset across `main.c`, `interp.c`, `thread.c`, `lcdui.c`, `mem.c`, `m3g.c`, `jz.c`, and `res.c`. Verified with ASan+UBSan+LSan 4-game back-to-back stress test (`ac2 → ac-reve → ac3 → ac2`).
- **UsbCast instant-exit fix (`fp_platform.c`):** Upstream `usbio.c:usb_write()` omits `s += len` on final `<= 64 B` chunks, returning `0` for 1-byte ACKs (`'R'`, `'K'`, `'Q'`). `fp_usb_write()` now returns `(int)len` after synchronous TX completes, with a peek buffer in `fpj_usb_pump()`.
- **Visual revamp (`fp_font.c`, `fp_menu.c`):** Replaced 8×8 list with proportional 13 px DejaVu Sans Condensed, 15 px row pitch, rounded selection pill with cyan-blue accent bar, header/footer bars, hairline dividers, and scrollbar thumb.
- **Artifacts:** `fpj2me.bin` `345K` (`f571dea5...`), `fpjvm_rt.jar` `221K` (`49c0e6b3...`), `usbcast.jar` `3.4K` (`323cbbeb...`).

---

## November 2026 — Bring-Up & Hardware Milestones

<details>
<summary><b>(12) Full-Speed USB Bulk Streaming (<code>2026-11-25</code>) — 0.1–0.2 fps → 12–20 fps</b></summary>

Three stacked bottlenecks caused `"ACK timeout — resending"` spam:
1. `usb_fill()` called `fp_sleep_ms(2)` between partial reads, which quantized to ~10–16 ms timer ticks across 641 bulk packets (>5 s/frame).
2. Host timeouts resent a new `"FPJ2"` header mid-frame, forcing byte-by-byte resync.
3. Unbounded `pipewiresrc` queue fed stale frames.

**Fix:** Three-phase `usb_fill()` in `natives.c` (tight zero-sleep spin during ACTIVE streaming, ~16 ms keypad/exit polling, sleep only while IDLE pre-first-byte) + `queue max-size-buffers=1 leaky=downstream` in `usbcast_host.py`. Verified by `314/314` host checks including deterministic drip-mode tests.

</details>

<details>
<summary><b>(11) Cold-Boot USB Enumeration (<code>2026-11-25</code>) — <code>1782:4d00</code> from sdboot</b></summary>

With `LIBC_SDIO=3`, `entry.c` skips `usb_init()` and the SC6531E USB island boots powered down. Recovered the OEM sequence from `flash.bin` + SC6531E DS:

```text
[0x20501080] = 0x10       ; AHB power-enable SET (USB)
[0x8B000220] |= 0x20      ; GR module-control bit 5
wait 300 ms               ; island settle
adi 0x8200147C |= 1       ; LDO_USB off (soft disconnect)
USB_CTRL |= SELF_PWR | EN ; 0x90000000
usb_init()                ; arm EP0/EP2/EP3
adi 0x8200147C &= ~1      ; LDO_USB on -> D+ pull-up -> host sees 1782:4d00
```

Implemented idempotently in `fp_usb_init()` (adopts live FDL link if `USB_EN == 1`) plus `fpj_usb_pump()` inside `fp_sleep_ms()` to service EP0 enumeration while idle. Verified by `309/309` host checks.

</details>

<details>
<summary><b>(10) USB Screen Casting — UsbCast (<code>2026-11-25</code>)</b></summary>

Exposed fpdoom's raw vendor-class bulk USB (`1782:4d00`, EP OUT `0x02` / EP IN `0x83`) as `Connector.open("comm:usb")`, added `DirectGraphics.drawPixels` RGB565 fast row-`memcpy`, and designed the ACK-paced `FPJ2` protocol (`'R'` ready, `'K'` frame displayed, `'Q'` exit) with `UsbCast.jar` + `tools/usbcast_host.py`. Exit key `RSOFT` aborts blocked reads cleanly. Verified by `303/303` host checks.

</details>

<details>
<summary><b>(9) Complete <code>java.lang.Math</code> & Exception Stubs (<code>2026-11-25</code>)</b></summary>

Fixed *Wild West Guns* (`GloftWWGU`) boot freeze on missing `Math.max(JJ)J`. Added 20 pure-C Math overloads (shared quadrant-reduced degree-11 Taylor `gfx_sincos`, Newton `sqrt` with 1-ULP nudge, JLS `±0.0`/`NaN` rules — no `libm`), exception `<init>` stubs, `Integer.byteValue()`, `new String(char[],off,len)`, `Hashtable.remove()`, `Command`/listener stubs, and JSR-118 `clipRect`/`drawArc`/`fillArc`/`drawRoundRect`. Verified by `286/286` host checks.

</details>

<details>
<summary><b>(8) CLDC 1.1 / Java 5 Wrapper Boxing (<code>2026-11-25</code>)</b></summary>

Fixed AC2 (`GloftASC2`) sound-prompt freeze on missing `Integer.valueOf`. Implemented `Integer`/`Long`/`Boolean`/`Byte`/`Short`/`Character` wrappers (shared payload, pinned `Boolean.TRUE`/`FALSE` singletons), radix overloads, `StringBuffer.append(Z/Object)`, and `handle_rebind()` for `new String(byte[],off,len[,charset])`. Also caught and fixed a latent `String.valueOf(int)` bug (`buf[15] = 0`) that dropped the final digit of every formatted integer. Verified by `191/191` host checks.

</details>

<details>
<summary><b>(7) Stock-FPDoom LCD Refresh Flow (<code>2026-11-25</code>)</b></summary>

Per-frame SPI command bursts (`CASET`/`RASET`/`RAMWR`) collided with LCDC capture streams and caused persistent phase wrap. Made `fpj_lcd_gram_reset()` a default no-op (matching stock `fpmenu`, window installed once at boot), added `fpj_lcdc_wait_frame()` polling raw `LCDC_BASE->irq.raw & 1` (50 ms bound), and moved per-frame re-pin behind opt-in `-- --gram-repin`. Verified by `172/172` host checks.

</details>

<details>
<summary><b>(6) 544-Word Toroidal Wrap Fix (<code>2026-11-25</code>)</b></summary>

Diagnosed constant `(dx=32, dy=4) = 544 words` (`512` LCDC FIFO + `32` SPI TX FIFO) wrap as a stranded frame tail when commands fired on `TXF_REAL_EMPTY + !BUSY` while `tx_len = 20480` was still open. Added `fpj_spi_retire_frame()` gated on SPI `TX_END` (`int_raw` bit 8, 150 ms bound) before command bursts. Verified by `169/169` host checks.

</details>

<details>
<summary><b>(5) Bus-Idle Drain & Portrait D-Pad (<code>2026-11-25</code>)</b></summary>

Added `fpj_lcd_bus_idle()`, parked `HLD_EN`/`RGB565_EN` during SPI command bursts, and added `src/fpj_key.h` (`fpj_key_rotate()`) to clear only the keypad bits (`4..5`) of `sys_data.rotate` (`0x33 → 0x03`) so physical UP maps to Canvas UP (`-1`) instead of LEFT. Verified by `159/159` host checks.

</details>

<details>
<summary><b>(4) Native <code>128×160</code> Portrait Scanout (<code>2026-11-25</code>)</b></summary>

Undid `fpmenu`'s `--rotate 3` landscape `MADCTL` (`MV` bit) and swapped `CASET`/`RASET` (`160×128 → 128×160`) inside `lcd_appinit()` via pure-tested `src/fpj_lcd.h` and `fpj_lcd_apply_portrait()`, aligning DMA area (`20480` words) with GRAM window 1:1. Verified by `134/134` host checks.

</details>

<details>
<summary><b>(3) AC1 End-to-End — JSR-118 Conformance (<code>2026-11-25</code>)</b></summary>

The "350-second blinking G logo" was AC1's invisible `"DO YOU WANT SOUND?"` prompt. Fixed four JSR-118 bugs: `setClip()` now **replaces** (not intersects); opaque black nudged to `0x0001` (not `PX_TRANSP`); mutable images initialize to `0xFFFF` white; event queue keeps full signed `int` (so `SOFT1 = -6` isn't truncated to `250`). Also hooked `Thread.yield()` to `midp_paint_pump()`, added `Sound.init([BI)V`, `fillTriangle`, `getRecord(I[BI)I`, and real `System.out`/`.err`. Verified by `115/115` host checks.

</details>

<details>
<summary><b>(2) AC1 Splash Slow-Motion Fix (<code>2026-11-25</code>)</b></summary>

Fixed `0.47 fps` splash stall: Nokia `Sound.getState()` returned `0` (`SOUND_PLAYING`) instead of `1` (`SOUND_STOPPED`); added per-class `cp_cache` (field pointer + monomorphic `InvokeSite` inline cache, **4.7×** bytecode speedup on host); moved diag overlay draw strictly to `fp_lcd_flush()` and wrapped `M:` onto a 6th row. Verified by `98/98` host checks.

</details>

<details>
<summary><b>(1) AC1 Post-Splash NPE Loop — JAD & IGP (<code>2026-11-25</code>)</b></summary>

GLLib NPE-looped on `getAppProperty()` returning `null` for promo/URL keys. Added sibling `.jad` loader (`fpj_jad[]` overriding `MANIFEST.MF`), RFC-822 continuation unfolding, and non-null fallbacks (`URL-TEMPLATE-GAME`/`URL-OPERATOR` → `"http://localhost/"`, `URL-PT` → `"0"`, `IGP-*`/`URL-*` → `""`). Verified by `85/85` host checks.

</details>

### 2026-11-24 — Early Bring-Up (M0–M1.5)

<details>
<summary><b>Expand all November 24 foundation fixes</b></summary>

- **AC1 green-screen hang (`fpj2me.bin 108,092 B`):** Implemented lazy `<clinit>` initialization (JVMS 5.5, superclass first), fixed inverted `lcmp` operands, and decoded modified UTF-8 (JVMS 4.4.7) string literals to UTF-16 (`str_from_utf8()`).
- **Real exceptions & GLLib hardening (`fpj2me.bin 106,448 B`):** Parsed `exception_table`, added `fpj_throw()`/`exc_unwind`, null-receiver NPEs, `Runtime.getRuntime()` singleton, `ldc class` mirrors, strict `Class.forName()`, cooperative `Thread.start()`, 2¹⁸-instruction liveness pump, `FullCanvas → Canvas` super chain, `Image.createRGBImage`/`getRGB`, `DataInputStream`/`ByteArray*Stream`, and `RecordStoreNotFoundException`.
- **AC1 array-bounds panic:** Zeroed `nret` before native dispatch, implemented `getClass()`/`getResourceAsStream()`/`InputStream`, added iterative 1024-entry GC mark worklist tracing `T_OBJECT` fields, and flat-file RMS fallback (`rms_<suite>_<store>.rms`).
- **AC1 green-freeze:** Graceful logged no-op synthesis for missing stub natives, visible red `fpj_panic` banner, synchronous `serviceRepaints()`, and pumping `Thread.sleep()`.
- **36 KB stack overflow fix:** Moved `tinfl_decompressor` (`8,376 B`) from C stack to static `.bss`, rewrote `class_load()` iteratively, and made classfile parsing bounds-checked. Verified with a generated 24-deep superchain JAR in a 36 KB-stack host thread (`56/56`).
- **Black screen / backlight off (closed):** Documented `fpmenu` backlight contract & FAT32 copy-size verification; added `-fno-stack-protector` and `-lgcc` to both link rules; added red `"no .jar files"` screen.
- **M0–M1.5 bring-up:** Fixed `lcd_appinit()` leaving `display.w2/h2 == 0`; fixed `aload_n`/`istore_n`, zero-arg `this` drop, `sig_ret_cells`, 64-bit pointer slots, and opcode-relative branch bases; added first JAR picker menu.

</details>

---

## Troubleshooting Color Guide

| Screen State | Meaning |
| --- | --- |
| **Black + backlight off** | `fpj2me.bin` never executed — check exact file size on FAT32 card and `config.txt` `$@` line |
| **Black + backlight on** | Running, but LCDC source window (`w2`/`h2`) is `0` |
| **Blue (`scanning`)** | Alive; enumerating SD folder |
| **Red (`no .jar files`)** | Wrong `--dir` or empty folder |
| **Green (`loading`)** | Opening JAR, parsing manifest, running `<clinit>` / `startApp()` (yellow line = last milestone) |
| **Red (`boot failed E:-N`)** | `E-1` bad zip, `E-2` no `MIDlet-1`, `E-3` class missing, `E-4` OOM, `E-5` no `startApp`, `E-6` uncaught exception |
| **Red (`fpj2me panic`)** | Unrecoverable VM state (stack/call overflow, OOM while throwing) |

---

<div align="center">

<sub>See <a href="README.md">README.md</a> for usage & controls · <a href="THIRD_PARTY_NOTICES.md">THIRD_PARTY_NOTICES.md</a> for licenses & attribution</sub>

</div>
