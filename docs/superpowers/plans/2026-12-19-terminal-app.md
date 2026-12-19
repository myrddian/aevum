# TERM Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Console windows become TERM windows: a LIBKIT program that shows a virtual console with no
bezel, the toolkit's scroll bar and a smooth 8×16 font drawn by the V2 GPU in every frame.

**Architecture:** Four parts that land in order. (A) A smooth font asset and a font bit in draw lists,
drawn by GUI2's tile program with a coverage ramp per style. (B) LIBKIT windows that can fill a tile,
and the draw-list GPU path in tiled frames. (C) TERM itself (`system/term/`), which owns a console,
starts a program on it and records changed rows as draw lists. (D) The desktop starts TERM for
console windows, with the text pane kept as a fallback.

**Tech Stack:** C99 subset (cons32cc) for TERM, LIBKIT and drawlist; HolyC for GUI2; Odin for
`tools/fontgen`; Python 3 for the authoring script and integration tests.

**Spec:** `docs/superpowers/specs/2026-12-19-terminal-app-design.md`

## Global Constraints

- V2 (`--graphics v2`) is the only hardware; the raster is 8-bit indexed. Tests boot `--graphics v2`.
- Files warn at 400 lines and fail at 450; routines fail at 100 lines; lines at most 120 columns.
- New C/HolyC files carry the GPL header and SPDX footer; files under `system/libkit`, `system/drawlist`,
  `system/libgui`, `system/include` carry the LGPL variant (`docs/coding-standard.md`).
- Guest C: no floating point, no `long long`, no VLAs. Blends are integer arithmetic.
- Outside material: record exact source and licence in `docs/provenance/sources.md` before use.
- Run make with `PATH="/usr/bin:$PATH"`. `make test` runs `make check` first; on this base `check` fails on
  FPGA files from #106, so verify with `make -k test` and report any error outside `fpga/`.
- Performance is measured by bench and profile, never asserted in `make test`.
- Targets (V2, full-height 80-column window): echo no slower than a text pane; one scrolled line ≤ 1M
  cycles; whole redraw ≤ 3M cycles; a flood measured against a text pane and logged.
- Smooth is TERM's font only. Copy is Ctrl+Shift+C, paste Ctrl+Shift+V; plain Ctrl+C/V reach the program.
- `gui_console_open` stays a text pane. The rescue console stays a text pane.

## Rulings made in planning (the owner may overrule)

- **LIBKIT pixel mode draws Smooth as Classic.** The design asked for thresholded Smooth there; that
  would put the 16 KB coverage table in every LIBKIT program. The desktop's software path does threshold.
- **Only TERM fills a tile.** Other LIBKIT programs (CREATE) keep switching to DESKTOP when they open.
- **`TERM=ON|OFF` in BOOT.CFG**, default ON in `system-v2.img` and `desktop-v2.img`, OFF in `gui-v1.img`
  and `gui-v2.img`, so the text-pane suites (`GUI_V2_TESTS`) keep testing the fallback path unchanged.
- **Console colours reach TERM through the theme reply**, which gains the theme's `textmap[16]`.

## Review Focus

1. The program in TERM ends while the window is open: the status line shows `done N`, the window stays
   until closed, and closing frees the console. (Task 9)
2. TERM is killed or crashes: its child task tree is killed first, so no SHELL lands on console 1 and
   takes the session's keyboard (ADR 0027's orphan rule). (Task 7)
3. Output floods while the user reads history and `serial` passes 128: the view clamps to the oldest kept
   row, never shows torn or stale rows. (Task 8)
4. A window wider or taller than a console can be (128×64) or smaller than one cell: the console is
   clamped, the remainder filled with paper. (Task 8)
5. More than 16 colour pairs on one screen: style slots round-robin and every cell keeps its colours.
   (Task 7)

---

## Part A: the smooth font

### Task 1: Smooth font asset and generator

**Files:**
- Create: `tools/fontsmooth/render.py` (authoring only, never run by the build), `assets/font8x16-smooth.txt`,
  `assets/fonts/<face>-OFL.txt` (the licence text)
- Modify: `tools/fontgen/main.odin`, `Makefile:83-87` (rule for `build/font8x16_smooth.h`),
  `docs/provenance/sources.md`, `REUSE.toml`
- Test: `tests/integration/fontbin.sh`

**Interfaces:**
- Produces: `build/font8x16_smooth.h` with `static const uint8_t cons32_smooth_font[16384];` — 256 glyphs ×
  16 rows × 4 bytes, coverage 0..15 per pixel, byte `i` of a row = `pix[2i] | pix[2i+1] << 4` (the PP's
  4 bpp order: low nibble is the even pixel). Also `build/font8x16_smooth.bin`, the same 16384 bytes.
- Asset format: per glyph a line `NN` (hex code), then 16 lines of 8 hex digits `0`–`f`, codes in order.

- [ ] **Step 1:** Pick an OFL monospace face with no Reserved Font Name; record name, version, URL, licence
  in `docs/provenance/sources.md` and add its OFL text. Commit only after the record exists.
- [ ] **Step 2: Write the failing test** in `fontbin.sh`: `build/font8x16_smooth.bin` is 16384 bytes; glyph
  `A` (0x41) has at least one pixel at 15 and at least one in 1..14; glyph 0x20 is all 0; the `.h` and
  `.bin` agree byte for byte.
- [ ] **Step 3:** Run `sh tests/integration/fontbin.sh` — FAIL (no smooth font).
- [ ] **Step 4:** Write `render.py` (Pillow; renders each code at 8×16 with 4×4 supersampling to coverage
  0..15, CP437 mapping; the shades and box-drawing range 0xB0–0xDF are copied from the classic font's
  geometry at full coverage so lines still meet at cell edges). Run it once, commit its output.
- [ ] **Step 5:** Add `--smooth` to `fontgen`: reads the asset, rejects a blank printable glyph or a bad
  digit, writes the `.h` or (`--smooth --bin`) the `.bin`.
- [ ] **Step 6:** Run the test — PASS. **Step 7:** Commit.

### Task 2: A font bit in draw lists

**Files:**
- Modify: `system/drawlist/drawlist.h`, `system/drawlist/encode.c`, `system/drawlist/run.c`,
  `spec/abi/libgui-v1.md` (type 17)
- Test: `tests/integration/gui/drawlist_test.c` (`make test-drawlist`)

**Interfaces:**
- Produces: `#define DL_STYLE_SMOOTH 0x100u` (in STYLE's k word); `bool dl_style_font(DlList *list,
  int32_t k, uint8_t fg, uint8_t bg, bool smooth)`; `dl_style` calls it with `false`.
  `DlTarget` gains `const volatile uint8_t *smooth` (the 16384-byte table, or null).
- `dl_check`: STYLE's k word must satisfy `(k & ~(0xF | DL_STYLE_SMOOTH)) == 0`.
- `dl_run`: a glyph in a Smooth style draws fg where coverage ≥ 8 and bg elsewhere when `smooth` is set,
  and the classic glyph when it is null.

- [ ] **Step 1: Failing tests:** `style_smooth_encodes` (words `[3|4<<16, 5|0x100, fg, bg]`);
  `check_accepts_smooth` (0x105 accepted, 0x205 and 16 refused); `run_smooth_threshold` (a target
  whose table has coverage 7 and 8 at two pixels draws bg and fg there); `run_smooth_null` (null table
  draws the classic glyph, identical to a Classic style).
- [ ] **Step 2:** `PATH="/usr/bin:$PATH" make test-drawlist` — FAIL. **Step 3:** Implement. **Step 4:** PASS.
- [ ] **Step 5:** Document the bit in `libgui-v1.md`: a desktop without it refuses the list (LIBKIT then
  paints pixels). **Step 6:** Commit.

### Task 3: LIBKIT styled text and console colours

**Files:**
- Modify: `system/libkit/kit.h`, `system/libkit/canvas.c`, `system/libkit/record.c`, `system/libkit/theme.c`,
  `system/libgui/protocol.h` (theme reply), `system/gui/theme_service.HC`, `make/kit.mk` (`LIBKIT_NAMES`)
- Test: `tests/integration/gui/kit_probe_record.c`, `tests/integration/gui/kit_probe.c`

**Interfaces:**
- Consumes: Task 2's `dl_style_font`, `DL_STYLE_SMOOTH`.
- Produces: `void kit_text_styled(KitCanvas *canvas, int32_t x, int32_t y, const char *text, int32_t count,
  uint8_t fg, uint8_t bg, bool smooth)` — fg/bg are palette indices, not roles; recording, it emits a
  STYLE keyed by `(fg, bg, smooth)`; in pixel mode it draws Classic.
  `KitTheme` gains `uint8_t text[16]` (console colour i → palette index) and `bool has_text`; the
  GUI_THEME_GET reply appends the 16 bytes; a 20-byte reply leaves `has_text` false.

- [ ] **Step 1: Failing probes:** `record_styled_smooth` (the list holds STYLE with bit 0x100 and the given
  fg/bg, then TEXT with that slot); `record_styled_slots` (17 pairs in a row round-robin and every TEXT
  names the slot last set to its pair); `styled_pixel_classic` (pixel mode draws what `kit_text` would in
  the same colours); `theme_text_map` (a reply with textmap fills `text`, a 20-byte one does not).
- [ ] **Step 2:** `make test-libkit` — FAIL. **Step 3:** Implement. **Step 4:** PASS. **Step 5:** Commit.

### Task 4: Smooth text on the GPU

**Files:**
- Create: `system/gui/smooth_text.HC` (atlas upload and ramp)
- Modify: `system/gui/dl_text.HC`, `system/gui/dl_text_band.HC`, `system/gui/draw_service.HC` (software
  target's `smooth`), `make/gui.mk` (GUI2 depends on `build/font8x16_smooth.h`)
- Test: `tests/integration/gui/draw.py`, `tests/integration/gui/draw_client.c`

**Interfaces:**
- Consumes: `cons32_smooth_font`, the STYLE bit.
- A Smooth glyph's tile holds nibble `1 + c * 14 / 15` for coverage c in the opaque half and 0 for c = 0
  in the transparent half; it lives in its own 256×256 4 bpp atlas bound by its own tile binding
  (`list_smooth`), so a batch groups runs by font as well as by grid and clip.
- A Smooth slot's remap entry n (1..15) is the palette index nearest in RGB to
  `bg + (fg - bg) × (n - 1) / 14`, per channel, integer, over the theme's 256 palette entries, computed
  when the STYLE arrives and cached per `(fg, bg)`.

- [ ] **Step 1: Failing test** `smooth_shades` in `draw.py`: the client draws `"AAAA"` in a Smooth style,
  white on black, on DESKTOP; the raster under the glyphs holds at least one index that is neither fg nor
  bg, and every index there is fg, bg or a ramp entry. `classic_unchanged`: the same in Classic holds only
  fg and bg.
- [ ] **Step 2:** `make test-libgui` (which runs `draw.py`) — FAIL.
- [ ] **Step 3:** Implement; the software path passes `t.smooth = cons32_smooth_font`.
- [ ] **Step 4:** PASS, and `make test-create` and `make test-libkit` still PASS. **Step 5:** Commit.

## Part B: TERM's windows in every frame

### Task 5: A LIBKIT window that fills a tile

**Files:**
- Modify: `system/gui/surface.HC` (`SurfaceOpen`), `system/gui/pane.HC`, `system/gui/layout.HC`,
  `system/gui/gui.h` (pane field), `system/gui/commands.HC`
- Test: `tests/integration/gui/term_tile.py` (new, target `test-gui-v2-term-tile` in `make/gui.mk`, added to
  `test-gui-v2`)

**Interfaces:**
- Produces: `static I32 PaneReserve(class GuiState *g, I32 task)` — makes the tile `PaneSplit` would, as a
  `PANE_SHARED` pane with `reserved_task = task` and nothing shown; `SurfaceOpen` from that task (or a
  task it started) attaches to the reserved pane at the tile's size without `DeskToggle`; a reservation
  that no window claims within 5 s, or whose task ends, closes. On DESKTOP it behaves as today.
- Tile size changes reach the client as the resize LIBKIT already handles (`KIT_EV_RESIZE`).

- [ ] **Step 1: Failing test:** on `gui-v2.img` (boots MAIN), a test command starts the menu probe client
  through `PaneReserve`; the frame stays MAIN, the client's pixels appear inside the tile's bounds, a split
  of the neighbour resizes it and the client redraws at the new size.
- [ ] **Step 2:** FAIL. **Step 3:** Implement. **Step 4:** PASS, and `make test-gui` PASS. **Step 5:** Commit.

### Task 6: Draw lists on the GPU in tiled frames

**Files:**
- Modify: `system/gui/draw_gpu.HC` (`GpuReady`, `DrawDesk`, `DrawHold`), `system/gui/compose.HC`
  (`DeskUpload` texture creation reusable per pane), `system/gui/pixel_pane.HC` (compose a textured pane
  with `draw_copy` from its texture), `system/gui/staging.HC`
- Create: `docs/adr/0069-draw-lists-in-every-frame.md` (amends ADR 0067)
- Test: `tests/integration/gui/term_tile.py`

**Interfaces:**
- `GpuReady` no longer requires `ON_DESK`: a pane in the shown frame with a texture runs lists on the GPU.
  A tiled shared pane gets a texture as a desktop window does; the frame hold and expose logic apply to
  the shown frame. Switching frames retires or keeps textures as closing a window does today.

- [ ] **Step 1: Failing test** `tiled_gpu`: Task 4's Smooth client in a reserved tile on MAIN shows ramp
  indices (the software path would show only fg and bg); `tiled_switch`: switching to DESKTOP and back
  redraws the tile intact.
- [ ] **Step 2:** FAIL. **Step 3:** Implement; write ADR 0069. **Step 4:** PASS, plus `make test-gui`,
  `make test-create`, `make test-create-replay`. **Step 5:** Commit.

## Part C: TERM

### Task 7: TERM shows and drives a console

**Files:**
- Create: `system/term/term.c` (main, arguments, loop, child start and teardown), `system/term/view.c`
  (`TermView` class: rows from `ConRows`, drawing), `system/term/ink.c` (attribute → palette with the
  contrast rule of `pane_ink.HC:45-68`), `system/term/keys.c` (Ctrl/Shift tracking, `ConPush`),
  `system/term/term.h`, `make/term.mk`
- Modify: `Makefile` (include `make/term.mk`; put `build/programs/TERM` at `/BIN/TERM` in
  `build/system-v2.img`, near line 874)
- Test: `tests/integration/gui/term.py` (target `test-term`, added to `make test`)

**Interfaces:**
- Consumes: `kit_text_styled`, `KitTheme.text`.
- `TERM [program [args...]]`: default `/BIN/SHELL`. `ConCreate(cols, rows)` from the body size,
  `ConChildren(id)`, `TaskRunWith`, `ConChildren(0)`. Ending (close, KILL, crash path in its exit
  handler) kills the child tree before `ConFree`.
- `TermView` draws each changed row as runs of equal attribute with `kit_text_styled`, cursor as a block.
  Margin 4 px on every side, body colour fill, no bevel.

- [ ] **Step 1: Failing tests:** `term_shell` (launch `term` from the GUI command line; typing `echo hi`
  and Enter puts `hi` in the TERM console's `console_cells`; the pixels at the margin are the body colour);
  `term_colours` (a program printing 17 colour pairs: each cell's raster index matches `ink` of its
  attribute); `term_kill` (kill TERM's task: no SHELL is left on console 1, `task_list` has no orphan).
- [ ] **Step 2:** FAIL. **Step 3:** Implement. **Step 4:** PASS. **Step 5:** Commit.

### Task 8: Scrolling, history, resize

**Files:**
- Modify: `system/term/view.c`; Create: `system/term/history.c`
- Test: `tests/integration/gui/term.py`

**Interfaces:**
- A `ScrollBar` (`KIT_PROP_RANGE = (count + rows) << 16 | rows`) at the right edge, inside the margin.
- Live view: when `ConRowsInfo.top` moved by k (0 < k < rows), `kit_scroll(text area, -16k)` then draw
  the new rows; otherwise draw what changed. Rows are coalesced: one read per step, whatever arrived.
- History: wheel and bar move an offset into `ConScrollback`; new output keeps the first shown line
  (offset += rows scrolled out, clamped to `count`); a key returns to live. Re-read rows when `serial`
  changed during a read.
- Resize: `ConResize(id, min(cols,128), min(rows,64))`, then read with `all`.

- [ ] **Step 1: Failing tests:** `term_history` (in Classic, print 60 numbered lines; three wheel notches
  move the view up 9 lines, read off the raster with the tests' glyph matcher, since `console_cells`
  shows only the live grid; a key returns to live); `term_flood_history`
  (while reading history, print 200 lines: the shown first line is the clamped oldest row, no crash);
  `term_resize` (resize the window: the console's size from `console_cells` follows, clamped at 128×64);
  `term_tiny` (smallest window keeps a 1×1 console).
- [ ] **Step 2:** FAIL. **Step 3:** Implement. **Step 4:** PASS. **Step 5:** Commit.

### Task 9: Menus, copy and paste, exit status

**Files:**
- Create: `system/term/select.c`; Modify: `system/term/term.c`, `system/term/keys.c`, `system/term/view.c`
- Test: `tests/integration/gui/term.py`

**Interfaces:**
- Menus: File (Close), Edit (Copy, Paste), View (Smooth, Classic — checked item). Smooth is the default.
- Drag selects whole cells across history and live rows; Copy puts the text, trailing blanks trimmed per
  line, lines joined by `\n`, through `gui_clip_copy` as `GUI_CLIP_TEXT`; Paste pushes each byte with
  `ConPush` as type 7. Ctrl+Shift+C / Ctrl+Shift+V do the same.
- When the program ends, the status line reads `done N` and the window stays until closed.

- [ ] **Step 1: Failing tests:** `term_copy_paste` (select `hi`, Ctrl+Shift+C, `gui_clip_read` via a probe
  equals `hi`; Ctrl+Shift+V types it at the prompt); `term_ctrl_c_passes` (Ctrl+C reaches the program:
  a running `sleep`-style command is interrupted as in a text pane); `term_classic` (View → Classic draws
  only fg/bg indices); `term_exit` (`exit` in SHELL: status shows `done 0`, closing frees the console).
- [ ] **Step 2:** FAIL. **Step 3:** Implement. **Step 4:** PASS. **Step 5:** Commit.

## Part D: the desktop uses TERM

### Task 10: Console windows open as TERM

**Files:**
- Modify: `system/gui/pane.HC` (`PaneOpen`), `system/gui/commands.HC` (`CommandOpen`), `system/gui/frame.HC:62`,
  `system/gui/object_actions.HC` (`ObjectDefault`, `ObjectListen`), `system/gui/config.HC` (`TERM=`),
  `make/gui.mk` and `Makefile` (BOOT.CFG lines per the ruling), `system/term/term.c` (`--type TEXT`)
- Test: `tests/integration/gui/term.py`, `tests/integration/gui/objects.py`

**Interfaces:**
- With `TERM=ON`, a text-pane open starts `/BIN/TERM program args` with `PaneReserve`; Logo, pixel
  programs listed in `/SYS/PIXELS.TXT`, `gui_console_open` and the rescue console are unchanged. If
  `/BIN/TERM` is missing or `TaskRun` fails, the text pane opens as today.
- `ObjectListen` passes its form as `--type FORM`; TERM pushes it as characters once the program runs.

- [ ] **Step 1: Failing tests:** `term_default` (on `desktop-v2.img` the boot shell and a new pane are TERM
  windows); `term_fallback` (with `/BIN/TERM` removed from the image, a new pane is a text pane);
  `objects.py` Listener flow passes with `TERM=ON`.
- [ ] **Step 2:** FAIL. **Step 3:** Implement. **Step 4:** PASS, plus `make -k test` with no error outside
  `fpga/`, and `make test-desktop`. **Step 5:** Commit.

### Task 11: Measure and log

**Files:**
- Create: `tests/gui/term_bench.py` (target `bench-term`, not in any test target)
- Modify: `docs/research/perf-log.md`, `spec/abi/libgui-v1.md` if anything observable changed since Task 2

- [ ] **Step 1:** Bench, TERM against a text pane on V2, full-height 80 columns: echo latency of one
  key, one scrolled line, a whole redraw (Page Up in history, resize), a flood (`ls /BIN` repeated to 2,000
  lines). Sampled profile for the first three (CREATE's method: period 200).
- [ ] **Step 2:** Log a section with the table and whether each target holds; a missed target is reported,
  not hidden. **Step 3:** Commit.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
