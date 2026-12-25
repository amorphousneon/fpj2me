
<div align="center">

# fpj2me

**A compact J2ME (CLDC 1.1 / MIDP 2.0) virtual machine for Spreadtrum SC6531E feature phones**

Runs unmodified `.jar` MIDlets from an SD card on ARM926EJ-S handsets (~100 MHz, no FPU, 4 MB PSRAM, `128×160`–`240×320` LCDs) — built cleanly on top of an unmodified and vanilla [FPDoom](https://github.com/ilyakurdyukov/fpdoom) platform layer. 

CAN BE RUN ON VANILLA FPDOOM, no need for a modified fork.

</div>
<p align="center">
<img width="256" height="320" alt="shot3_2x" src="https://github.com/user-attachments/assets/b8cc0264-89cb-4dc0-990b-62e34e9b5125" />
<img width="256" height="320" alt="shot1_2x" src="https://github.com/user-attachments/assets/28ece183-4039-4e32-befd-bad88a815e84" />

</p>

---

## Highlights

- **Zero upstream edits:** Lives self-contained inside `fpdoom/fpj2me/`; upstream `fpdoom/` remains 100% untouched.
- **Bytecode VM + optional Jazelle DBX:** C bytecode interpreter with optional ARM926EJ-S hardware bytecode assist (`jazelle = off | loops | auto | on`) and lazy-allocated dispatch tables (`calloc()` only when Jazelle is enabled).
- **Low-memory GC & swap file:** Mark-and-sweep collector with size-binned small allocations, dynamic metadata growth, safe 4 MB PSRAM sizing, and optional SD swap (`fpjvm.swp`) for decoded images and `Image2D` textures.
- **On-phone launcher (`fp_menu`):** DejaVu Sans UI with real `MIDlet-Name` titles (from `META-INF/MANIFEST.MF` / sidecar `.jad`), cached `12×12` PNG icons, smooth ping-pong marquee scrolling for long names, and built-in green-pinned tools:
  - **Image Viewer:** Streaming row-by-row 24-bit BMP browser for `/fpbin/shots/` (zero full-frame allocation, newest-first sorting, two-step delete confirmation).
  - **Settings:** Scrollable live editor for `/fpbin/fpjvm.cfg` with crash-safe backup-swap writes (preserves comments, CRLF/LF endings, inline comments, and custom/unrecognized keys) and immediate reload.
- **Screenshot & diagnostic overlay (`* + #`):** Available in both games and `fp_menu`:
  - Clean streaming 24-bit BMP screenshots (`0` while overlay is open) written sequentially to `/fpbin/shots/shot_XXXX.bmp` without burning the overlay banner into the capture.
  - Live FPS, free Java heap (`H:`), largest free PSRAM block (`R:`), key-queue/dispatch/present counters (`Q/D/P/C/T`), and compact error readout in-game.
  - 5-second continuous Decline-key hold force-exit back to `fp_menu` with full `vm_reset_all()` cleanup.
- **Graphics & 3D:**
  - **LCDUI & Nokia UI:** `Canvas`, `FullCanvas`, `GameCanvas`, `Graphics`, `Image`, built-in DejaVu Sans fonts, `Form`, `List`, `Alert`, `TextBox`, `DirectGraphics`, frame-synchronized `KEYUP` deferral for polled-input games, and fast 1:1 unscaled `memcpy` presentation.
  - **JSR-184 (M3G) & Nokia M3D:** Fixed-point software rasterizer with perspective-correct texturing, depth buffer, blending, lighting, fog, morphing, keyframe animation, `.m3g` loading, shared M3D triangle caches, and configurable speed knobs.
  - **Zero-cost audio stubs:** `javax.microedition.media.*` and `com.nokia.mid.sound.*` return immediately without buffering streams, sleeping, or spawning threads.
- **UsbCast:** Companion `usbcast.jar` MIDlet and `usbcast_host.py` script for live `128×160` RGB565 screen casting over SC6531E raw bulk USB (`1782:4d00`) with dirty-rect updates.
- **Slim release footprint:** Optional diagnostics (`draw_test`, `jzprobe`, `fp_bench`, `dump_poly`) are gated behind `Makefile` flags defaulting to `0`, keeping static `.bss` lean on 4 MB PSRAM devices.
- Tested only on **itel i2163**. 
- Verified hardware: itel it2163 (i2163) — Spreadtrum SC6531E, ARM926EJ-S @ 208 MHz, ARMv5TE, no FPU (soft-float via libgcc), 4 MB PSRAM, 128x160 RGB565 LCD, launched by fpmenu (running from sdboot) from a FAT32 SDHC microSD card.
- What that means in practice: drop `fpj2me.bin` next to your Doom binaries in `/fpbin/`, drop 128x160 J2ME game jars into `games/fpj2me/` and Java games run on the phone, with a native 128x160 portrait screen, an upright D-pad, and the same LCD refresh flow vanilla fpdoom uses.

---

## Controls

| Context | Input | Action |
| --- | --- | --- |
| **Game Menu (`fp_menu`)** | `Up`/`Down` (`2`/`8`) | Navigate (wraps, auto-repeat) |
| | `Center`/`5`/`LSOFT` | Open tool or launch selected `.jar` |
| | `RSOFT` | Exit `fpj2me` |
| | `* + #` | Toggle menu screenshot overlay |
| **Image Viewer** | `Up`/`Left` · `Down`/`Right` | Previous / next screenshot (wraps) |
| | `Center`/`5`/`*` | Toggle filename & index footer |
| | `0` (×3) | Delete confirmation (`0:DEL?` → `0:SURE DEL?` → delete) |
| | `Back`/`RSOFT`/`Decline` | Return to `fp_menu` |
| **Settings** | `Up`/`Down` (`2`/`8`) | Move selection |
| | `Left`/`Right`/`Center`/`5`/`LSOFT` | Cycle option value |
| | `Back`/`RSOFT`/`Decline` | Save changes atomically (if dirty) and return |
| **In-Game Overlay** | `* + #` | Toggle compact diagnostic & capture overlay |
| | `0` (overlay open) | Save clean 24-bit BMP to `/fpbin/shots/shot_XXXX.bmp` |
| | Hold `Decline` 5 s (overlay open) | Force-exit cleanly back to `fp_menu` |
| **In-Game Console** | `Power + Dial` | Toggle text log console |

---

## Configuration (`/fpbin/fpjvm.cfg`)

A clean default `fpjvm.cfg` is generated automatically if missing. Key options:

| Key | Values | Description |
| --- | --- | --- |
| `lcd_resolution` | `auto` \| `WxH` | Physical panel size (e.g., `128x160`, `240x320`) |
| `midlet_resolution` | `auto` \| `WxH` | Canvas size reported to games |
| `scale` | `none` \| `fit` \| `integer` \| `stretch` | Screen scaling mode |
| `draw_direction` | `0` \| `90` \| `180` \| `270` | Software framebuffer rotation |
| `fps_limit` | `auto` \| `<n>` \| `0` | Frame limiter (`0` = unlimited) |
| `vsync` | `0` \| `1` | Wait for LCD refresh before next frame |
| `swap` / `swap_kb` | `0` \| `1` / KB | Evict idle decoded images/textures to `fpjvm.swp` |
| `jazelle` | `off` \| `loops` \| `auto` \| `on` | ARM Jazelle DBX mode (`off` forces pure C execution) |
| `m3g_res_div` | `0` \| `2` \| `3` \| `4` | Render 3D scene at `1/N` scale (`0` = native) |
| `m3g_skip_tiny` | `0` \| `2` \| `4` \| `6` | Skip M3G triangles smaller than `N` pixels |
| `m3g_affine` | `0`–`3` | Relax perspective correction for faster texturing |
| `m3d_all_float` | `0` \| `1` | Nokia M3D integer (`0`) vs. float (`1`) pipeline |
| `err_log` | `0` \| `1` | Append exception trace to `/fpbin/fpjvm_err.txt` |
| `key_log` | `0` \| `1` | Append keypad/thread trace to `/fpbin/fpjvm_key.txt` |
| `fps_log` | `0` \| `1` | Log periodic FPS stats to console |
| `platform` | string | `microedition.platform` property (e.g., `Nokia6300`) |

---

## Building

Requires `clang`/`llvm-objcopy`/`lld` targeting `armv5te-none-eabi` and JDK 8 (`javac`/`jar`) for the runtime library.

```bash
# Release phone binary (fpj2me.bin), runtime library (fpjvm_rt.jar), and UsbCast (usbcast.jar)
make
make rt
make usbcast

# Host PC test binary (build/fpjvm)
make host
```

### Optional Build Flags (all default to `0`)

| Flag | Purpose when set to `1` |
| --- | --- |
| `WITH_DRAWTEST=1` | Include `-drawtest` pattern test (`38.4 KB` `.bss`) |
| `WITH_JZPROBE=1` | Include `jzprobe.c` and `-jzprobe` silicon probe |
| `WITH_BENCH=1` | Include `-bench` CPU/memory/swap benchmark |
| `WITH_DUMP_POLY=1` | Include `dp_ring` (`28 KB` `.bss`) polygon dump capture |

Example debug build:

```bash
make WITH_DRAWTEST=1 WITH_JZPROBE=1 WITH_BENCH=1 WITH_DUMP_POLY=1
```

---

## Project Layout

| Path | Description |
| --- | --- |
| `main.c` | Entry point, config loading, PSRAM sizing, menu loop & `vm_reset_all()` |
| `fp_platform.c`, `fpj_lcd.h`, `fpj_key.h` | SC6531E LCD/SPI/LCM, keypad rotation, FAT helpers, USB bulk transport |
| `fp_menu.c`, `fp_font.c`, `fontdata.c` | DejaVu Sans game launcher, marquee, `* + #` screenshot overlay |
| `menu_meta.c`, `menu_shots.c`, `menu_cfg.c` | Manifest/JAD metadata & icon loader, streaming BMP viewer, atomic CFG editor |
| `mem.c`, `loader.c`, `interp.c`, `thread.c`, `natives.c`, `res.c`, `fpmath.c` | Core JVM, GC, class loader, interpreter, green threads, JAR/inflate, soft-float math |
| `lcdui.c`, `jpeg.c`, `m3g.c` | LCDUI graphics, PNG/JPEG decode, shared streaming BMP writer, M3G/M3D rasterizers |
| `jz.c`, `jz_asm.s`, `jzprobe.c` | Optional ARM Jazelle DBX backend & hardware probe |
| `compat/` | Drop-in LFN-capable `microfat.c` / `microfat.h` (ABI-checked against upstream) |
| `rt/` | CLDC 1.1 / MIDP 2.0 / M3G / M3D / Nokia UI Java sources (`fpjvm_rt.jar`) |
| `usb/UsbCast.java`, `usbcast_host.py` | Phone receiver MIDlet and PC host sender for UsbCast |
| `host_main.c`, `tests/` | PC host runner and Java test suite |

---

## Limitations

- No audio playback (MMAPI / Nokia sound packages are lightweight zero-cost stubs).
- No real networking (GCF supports `comm:usb` for UsbCast only).
- `SkinnedMesh` and Mascot Capsule (Micro3D) are not implemented.

---

ALSO CHECK OUT MY FPDOOM FORK: [SakuraFPDoom](https://github.com/amorphousneon/sakurafpdoom)

---

## License & Attribution

Built on [FPDoom](https://github.com/ilyakurdyukov/fpdoom) (Unlicense). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and [LICENSE-fonts.txt](LICENSE-fonts.txt) for bundled third-party notices and licensing details and [LICENSE](LICENSE) for this repository's GPLv3 license.
