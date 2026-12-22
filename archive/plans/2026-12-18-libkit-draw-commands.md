# LIBKIT Draw Commands Implementation Plan

<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or
> superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** LIBKIT sends the desktop draw commands instead of pixels, and the desktop runs them on the V2 GPU into the
window's texture, so text, fills and scrolls cost no CPU work per pixel.

**Architecture:**
- **`system/drawlist/`, a new C library:** it defines the command format, an encoder and a software executor. LIBKIT
  links the encoder. Both desktops link the executor, which is also the byte-for-byte reference.
- **gui.v1 type 17:** carries one list per client step.
- **GUI2:** runs lists on the GPU for floating windows with a texture, and in software everywhere else.

**Tech Stack:**
- C99 subset (cons32cc) for `system/drawlist`, LIBKIT and LIBGUI.
- HolyC32 for the desktop, `system/gui`.
- CORE, LIBDRAW and the PP tile program (`system/gui/tile_text.HC`).
- Python integration tests on `build/cons32-mcp`.

**Spec:** `archive/designs/2026-12-18-libkit-draw-commands-design.md`

## Global Constraints

- Follow `AGENTS.md` and `docs/coding-standard.md`: files warn at 400 lines and fail at 450, routines warn at 60 and
  fail at 100, lines at most 120 columns. Split files along responsibilities rather than cramming.
- Run make as `PATH="/usr/bin:$PATH" make ...` (Homebrew `ar` and Anaconda `jq` break the build). Never run
  `make test-selfhost`.
- Run `make test` before every commit, and `make test-libkit`, `make test-create` and `make test-desktop` when GUI code
  changed. Benches are measurement, never part of `make test`.
- gui.v1 type **17** is draw. The request is `GuiDraw { int32_t window; uint32_t page; KSharedRange list;
  uint32_t flags; }`. `window` is the window's current handle, and `page` is the byte offset of the client's writable
  image in the window range, as for present rectangle. Bit 0 of `flags` is **continues**.
- The command buffer is a separate shared allocation of **16 KiB** per window, made on first use.
- The new event word is **expose**, `GUI_EVENT_EXPOSE 0x0F000000u`. It goes only to panes that have sent a draw list.
- A desktop that knows type 17 never refuses a well-formed list for a window's whole life. Only an older desktop
  refuses: it answers `KERR_INVALID` to the first list, and LIBKIT then uses pixels and presents for the window's
  lifetime.
- `STYLE` slots: **16**. Glyphs are **8 x 16**, from the software font, drawn exactly as `kit_text` draws them.
- Output must equal LIBKIT's pixel drawing byte for byte, on every display profile.
- **V2 is the only hardware** (`--graphics v2`, what `make bench-create` runs). The `emulator_1` and `emulator_2`
  profiles are obsolete: they may take the software path, and no GPU work targets them. Targets, on V2:
  - a code wheel notch costs CREATE plus GUI2 at most **3M** cycles (about 10M now);
  - a whole code-view redraw costs at most **3M** cycles (about 14M now).
- gui.v1 changes go in `spec/abi/libgui-v1.md`. The protocol gets an ADR in `docs/adr/`, numbered after the newest
  one.

## Review Focus

1. **A tooltip or a modal dialog over a scrolled view in command mode.** `COPY` must not move the overlay's pixels:
   LIBKIT keeps its `covered` fallback and damages the view instead. Tested in Task 5.
2. **The desktop losing the window's texture** (a full-screen handoff, Ctrl+Alt+F12 and back, an epoch change). The
   window must come back exactly through expose, not stay blank or stale. Tested in Task 6.
3. **A step larger than 16 KiB**, such as a full redraw of a dense code view or a theme change. It must go as several
   lists, and the screen must never show half of it. Tested in Tasks 3 and 5.
4. **A resize while scrolls or lists are pending.** Pending scrolls are dropped and the window is redrawn whole at its
   new size. Tested in Task 5.
5. **A covered or minimised window that keeps drawing.** Lists still land in its texture, and it is right when
   uncovered. Tested in Task 6.

---

### Task 1: Spike: can the PP tile program draw a text row into a window texture? (throwaway)

**Files:**
- Scratch only, under the session scratchpad. Nothing in this task is committed except the results paragraph in
  `archive/research/perf-log.md`.

**Interfaces:**
- Consumes: `system/gui/tile_text.HC` (`TileOpen`, `TileUpdate`, `TileDraw`) and `core_begin_bands` / `core_draw`.
- Produces: a go or no-go, per profile, written in the perf log.

- [ ] **Step 1:** In a scratch copy of the desktop, on a key or a timer, have GUI2 draw one 100-glyph row of the
  starter `GAME.C` text with the tile program into CREATE's window texture at (208, 96). Use bands over a subview of
  the texture, and mark the screen area damaged.
- [ ] **Step 2:** On `--graphics v2` and on the obsolete `emulator_2` profile, measure:
  - GUI2's CPU cycles for that row, with a sampled profile (`profile_start`, period 200), the way
    `scratchpad/prof2.py` grouped them;
  - the frame's GPU cost (`core_measure`).
- [ ] **Step 3:** Compare the row's pixels with LIBKIT's `kit_text` of the same row (a screen dump of both).
- [ ] **Step 4: Decide.** A profile goes if its row costs under **20K** CPU cycles, the frame still fits and the
  pixels match.
  - If V2 fails, stop and report the numbers to the owner.
  - If only `emulator_2` fails, note that its `TEXT` stays in software (Task 7 skips it).
- [ ] **Step 5:** Write the numbers and the verdict as a short "Draw-command spike" section at the end of
  `archive/research/perf-log.md`, then commit that file alone.

### Task 2: The drawlist library: format, encoder and software executor

**Files:**
- Create: `system/drawlist/drawlist.h` (format, opcodes, the `DlList` encoder and the executor's API)
- Create: `system/drawlist/encode.c` and `system/drawlist/run.c`
- Create: `tests/integration/gui/drawlist_test.c`, a host program like `diag_test.c`
- Modify: `make/gui.mk`: `build/drawlist.o` (cons32cc), plus a `test-drawlist` target that is part of `make test`

**Interfaces:**
- Produces:
  - **Words.** A list is little-endian 32-bit words. Each command starts with a header word, `op | words << 16`,
    where `words` counts the whole command.
  - **Opcodes:**
    - `DL_CLIP` 1: x, y, w, h.
    - `DL_FILL` 2: x, y, w, h, index.
    - `DL_STYLE` 3: k, fg, bg.
    - `DL_TEXT` 4: x, y, count, then count (char, style) byte pairs packed little-endian into words.
    - `DL_COPY` 5: sx, sy, w, h, dx, dy.
    - `DL_PIXELS` 6: x, y, w, h.
    - `DL_KEYED` 7: x, y, w, h, key.
  - **Names.** Every name is prefixed `dl_` or `Dl`, so nothing clashes with LIBDRAW's `draw_*`, which GUI2 also
    links. Opcode macros are `DL_CLIP` and so on.
  - **Encoder:** `typedef struct { uint32_t *words; int32_t capacity, count; } DlList;`, plus:
    - `bool dl_clip(DlList *l, int32_t x, int32_t y, int32_t w, int32_t h)`
    - `bool dl_fill(DlList *l, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t index)`
    - `bool dl_style(DlList *l, int32_t k, uint8_t fg, uint8_t bg)`
    - `bool dl_text(DlList *l, int32_t x, int32_t y, const uint8_t *chars, const uint8_t *styles, int32_t count)`
    - `bool dl_copy(DlList *l, int32_t sx, int32_t sy, int32_t w, int32_t h, int32_t dx, int32_t dy)`
    - `bool dl_pixels(DlList *l, int32_t x, int32_t y, int32_t w, int32_t h, int32_t key)`, which encodes PIXELS
      when `key < 0` and KEYED otherwise
    - each returns false, writing nothing, when the command would not fit.
  - **Executor:** `typedef struct { uint8_t *pixels; int32_t stride, height; const uint8_t *page;
    const volatile uint8_t *font; } DlTarget;`, and `int32_t dl_run(const DlTarget *t, const uint32_t *words,
    int32_t count, int32_t bounds[4])`.
    - It returns 0, or `KERR_INVALID` for a malformed list. It never draws a malformed list at all: it validates
      first.
    - It writes the union of what it touched into `bounds`.
    - `page` is the client's writable image, the same size as `pixels`.

- [ ] **Step 1: Write the failing host tests** in `drawlist_test.c`, on a 64 x 48 target with a synthetic font in which
  glyph c's row r is `c ^ r`:
  - `fill_clipped`: a FILL that crosses the CLIP changes only bytes inside both.
  - `text_matches_reference`: TEXT "Ab" with styles 0 and 1 equals a reference loop that draws bit 7 first, fg on a
    set bit, then bg.
  - `copy_overlap_down` and `copy_overlap_up`: a COPY of rows within one image by +16 and -16 equals `memmove`
    row by row.
  - `pixels_and_keyed`: PIXELS copies from `page`, and KEYED leaves the target where the page byte equals the key.
  - `malformed_rejected`: a header whose count runs past the list, an unknown op, and a STYLE k of 16 each return
    `KERR_INVALID` and leave the target untouched.
  - `encoder_full`: `dl_text` of 10,000 glyphs into a 16 KiB list returns false and leaves `count` unchanged.
- [ ] **Step 2:** Run `PATH="/usr/bin:$PATH" make test-drawlist`. Expected: it fails to build, since `drawlist.h` is
  missing.
- [ ] **Step 3: Implement `encode.c` and `run.c`.**
  - `run.c` validates the whole list, then draws.
  - TEXT clips per pixel only for glyphs that cross the clip, as `kit_text` does with `glyph` and `glyph_whole`.
  - COPY uses `memmove` per row, ordered by the sign of dy.
- [ ] **Step 4:** Run `make test-drawlist`. Expected: all six pass. Then run `make check`.
- [ ] **Step 5:** Commit "Add the drawlist command format and its software executor".

### Task 3: LIBKIT records its canvas calls

**Files:**
- Modify: `system/libkit/kit.h` (`KitCanvas` gains `DlList *list` and `bool overflow`; declare
  `kit_canvas_pixels`).
- Modify: `system/libkit/canvas.c`. When `list` is set, `kit_fill`, `kit_bevel` and `kit_text` record, and
  `kit_icon` draws into the page over a key prefill, then records KEYED. Split the file if it nears 400 lines.
- Modify: `make/kit.mk` (link `build/drawlist.o` into `build/libkit.o`; export `kit_canvas_pixels`).
- Create: `tests/integration/gui/kit_probe_record.c` (`check_record`), wired like `check_scroll`.

**Interfaces:**
- Consumes: Task 2's encoder and `dl_run`.
- Produces:
  - `void kit_canvas_pixels(KitCanvas *canvas, KitRect r, bool keyed)`. A class that wrote `canvas->pixels` in `r`
    calls it. When keyed, the class must first have filled `r` in the page with `KIT_CANVAS_KEY` (255) where it draws
    nothing.
  - `#define KIT_CANVAS_KEY 255u`
  - With `list` null, the canvas draws pixels exactly as today.

- [ ] **Step 1: Write the failing probe** `record_identity`.
  - For each built-in class, in a layout like `kit_probe_damage.c`'s plus a Tabs, a Button, a TextField, a disabled
    IconBar button and a StatusLine, draw the tree twice:
    - once with a pixel canvas;
    - once recording into a 64 KiB list with a stale page (filled with 0x5A), then `dl_run` over a 0x5A target with
      that page.
  - The two images must be equal.
  - Also add `record_split`: recording into a 2 KiB list sets `canvas->overflow` once a command no longer fits,
    and later calls record nothing. Task 5 consumes this.
- [ ] **Step 2:** Run `make test-libkit`. Expected: FAIL on `record_identity`.
- [ ] **Step 3: Implement recording in `canvas.c`.**
  - The canvas's clip is emitted as CLIP whenever it differs from the last one emitted.
  - Styles are assigned per list, up to 16. When they run out, the list re-emits STYLE slots from 0.
- [ ] **Step 4:** Run `make test-libkit`. Expected: every probe passes, the new ones included.
- [ ] **Step 5:** Commit "Record LIBKIT's canvas calls as draw commands".

### Task 4: gui.v1 draw, the LIBGUI call and the desktops' software path

**Files:**
- Modify: `system/libgui/protocol.h` (`GUI_DRAW 17u`, `GuiDraw`, `GUI_DRAW_CONTINUES 1u`, `GUI_EVENT_EXPOSE`)
- Modify: `system/libgui/client.c` and `compiler/runtime/include/cons32_gui.h`. Add
  `int32_t gui_draw(GuiWindow *w, const uint32_t *words, int32_t count, bool continues)`, which copies into the
  window's 16 KiB command allocation (made on first use, freed by `gui_close`) and calls type 17. Export it in
  `LIBGUI_NAMES`.
- Create: `system/gui/draw_service.HC`, included by `service.HC`. It maps and validates the list range, runs
  `dl_run` into `p->surface` with the client page as `page`, unions `bounds` into `p->patch`, and sets
  `p->drawn = true`. While continues is set, it holds the union in `p->draw_held` and moves it to `p->patch` with the
  last list.
- Modify: `system/gui/gui.h` (`Pane`: `drawn`, `draw_handle`, `draw_base`, `draw_held[4]`) and `make/gui.mk` (link
  `build/drawlist.o` into GUI and GUI2).
- Modify: `spec/abi/libgui-v1.md` (the call, type 17 in the protocol table, the expose word, the never-refuse rule).
- Test: `tests/integration/gui/client.c` (rejections) and a new `tests/integration/gui/draw_client.c` probe, run from
  the desktop suites.

**Interfaces:**
- Consumes: Task 2's `dl_run`.
- Produces: `gui_draw` as above. The desktop's reply is 0, `KERR_INVALID` for a malformed list or a foreign window, or
  `KERR_NOT_FOUND` for a closed window.

- [ ] **Step 1: Write the failing tests.**
  - `client.c`: type 17 with a range that is not the window's command allocation, with a list longer than its range,
    and from another task each give `KERR_INVALID`.
  - `draw_client.c`: a window draws FILL, TEXT, COPY and KEYED lists, then the screen region equals the same image
    presented with `gui_present_rect`. Run it on the V1 desktop and on GUI2.
- [ ] **Step 2:** Run `make test-desktop`. Expected: FAIL.
- [ ] **Step 3: Implement** the protocol, `gui_draw` and `draw_service.HC`. The command allocation is mapped once per
  pane and released with the pane.
- [ ] **Step 4:** Run `make test-desktop` and `make test`. Expected: PASS.
- [ ] **Step 5:** Commit "Add gui.v1 draw lists with the desktops' software executor".

### Task 5: LIBKIT windows draw with commands

**Files:**
- Modify: `system/libkit/paint.c`, `window_state.h` and `window.c`:
  - mode `KIT_DRAW_UNKNOWN`, `KIT_DRAW_LISTS` or `KIT_DRAW_PIXELS`;
  - a queue of up to 4 pending scrolls;
  - expose handling, which damages the whole window and is never delivered to the root;
  - `kit_window_draw_mode(KitWindow *, int32_t mode)`, a seam for tests.
- Modify: `system/create/mapview.HC`, `artview.HC` and any other CREATE code that writes `canvas->pixels`, so each
  calls `kit_canvas_pixels`.
- Modify: `system/create/` startup so that a leading `-pixels` argument forces pixel mode, for the replay tests.
- Create: `tests/gui/create_replay.py` (the scratch `same_screen.py` and `scroll_screen.py` replays, made into one
  test) and run it from `make test-create`.

**Interfaces:**
- Consumes: Task 3's recorder and Task 4's `gui_draw`.
- Produces:
  - **Paint in lists mode.** Each step records the pending scrolls as COPYs first, then each damaged rectangle as
    `CLIP`, face `FILL` and the objects' commands.
  - **Sending.** It sends one or more lists, with continues on all but the last. When `canvas->overflow` is set
    while recording a damaged rectangle, it truncates the list to the count before that rectangle's CLIP, sends what
    it has with continues, and records the rectangle again into the emptied list.
  - **First list refused.** If it gets `KERR_INVALID`, it switches to pixels mode and damages the whole window.
  - **Other send failures.** Any other failure keeps the step's damage and scrolls for the next step.
  - **Scrolling.** `kit_window_scroll` in lists mode queues a COPY in place of moving the page. It keeps
    `shift_damage`, the band damage and the `covered` fallback.

- [ ] **Step 1: Write the failing tests.**
  - `create_replay.py` replays every checkpoint of both scratch scripts twice, `create -pixels LONG` and
    `create LONG`, plus `create test c` for the first script. It asserts the 26 screens are equal pairwise.
  - Add checkpoints for:
    - a tooltip shown over the code view and then a wheel notch (Review Focus 1);
    - Select All on the 120-line file (a list over 16 KiB, Review Focus 3);
    - a window resize between two wheel notches (Review Focus 4).
- [ ] **Step 2:** Run `make test-create`. Expected: FAIL, since lists mode doesn't exist yet.
- [ ] **Step 3: Implement** lists mode in `paint.c`. If `paint.c` nears 400 lines, split the list sending into
  `system/libkit/send.c`.
- [ ] **Step 4:** Run `make test-libkit`, `make test-create`, `make test-desktop` and `make test`. Expected: PASS.
- [ ] **Step 5:** Run `make bench-create` and record the numbers. Expected: no faster yet, since GUI2 runs lists in
  software.
- [ ] **Step 6:** Commit "Draw LIBKIT windows with draw lists".

### Task 6: GUI2 runs FILL, COPY, PIXELS and KEYED on the GPU, with expose

**Files:**
- Create: `system/gui/draw_gpu.HC`, which records a list into the frame draft over `p->image`:
  - FILL becomes `draw_fill`;
  - COPY becomes `draw_copy` within the image;
  - PIXELS and KEYED upload rows into a staging ring, then `draw_copy` / `draw_key` them;
  - CLIP clips each command, and TEXT runs in software into a staging block and becomes PIXELS until Task 7.
- Modify: `system/gui/draw_service.HC`. Use the GPU path when the pane is on DESKTOP, has `texture` and `image`, and
  the display is not mid-loan. Otherwise use the software path.
  - On switching to GPU, upload the RAM surface once, as `DeskUpload` does for `update`. From then on, stop writing
    the surface.
  - After the last list of a step, call `DamageVisible` for its bounds.
- Modify: `system/gui/compose.HC` and `display_v2.HC`. On texture loss, a failed draft that held a list, or a loan
  restore, post `GUI_EVENT_EXPOSE` to every pane with `drawn`. Then go back to the software path until the client has
  redrawn.

**Interfaces:**
- Consumes: Task 4's `draw_service.HC` pane fields and Task 2's format.
- Produces: no new API. Lists draw faster.

- [ ] **Step 1: Write the failing tests.** Extend `create_replay.py` with:
  - a full-screen program launched and quit over CREATE (a loan), then a screen compare (Review Focus 2);
  - another window over CREATE while it scrolls, then uncovered (Review Focus 5).
- [ ] **Step 2:** Run `make test-create`. Expected: FAIL, because GUI2 does not yet send expose after the loan, so
  CREATE comes back stale.
- [ ] **Step 3: Implement** `draw_gpu.HC` and the expose paths.
- [ ] **Step 4:** Run `make test-create`, `make test-desktop` and `make test`. Expected: PASS. Then run
  `make bench-create` and a sampled profile. Expected: the code wheel notch's GUI2 share falls well below 5.2M.
- [ ] **Step 5:** Commit "Run draw lists on the V2 GPU, with expose after a lost image".

### Task 7: GPU TEXT with the tile program

**Files:**
- Create: `system/gui/dl_text.HC`. Per TEXT run:
  - write tile-map entries into a staging map, two 16-bit entries a glyph, as `TileUpdate` does;
  - load the list's STYLE slots into the remap table;
  - draw the run's rectangle with the tile program into a band target over `p->image`, at the run's pixel offset.
  - **Batching is required, not optional.** The spike measured about 35K cycles of LIBGFXCORE overhead per
    separate band draw (`archive/research/perf-log.md`, "Draw-command spike"). Draw every TEXT run of one list
    with as few tile draws as possible, ideally one band over the bounds of all of them. Map entries for runs
    that do not share an 8-pixel tile grid go in separate map areas within the same draw.
- Modify: `system/gui/draw_gpu.HC` to use it on V2. Move the tile program's set-up out of
  `compact_display.HC` into `dl_text.HC` if both profiles share it.

**Interfaces:**
- Consumes: the tile program (`tile_prog`, `font_src`) and Task 6's GPU path.

- [ ] **Step 1:** The replay tests already cover text. Add a checkpoint with 17 styles in one row (Select All plus
  the error line plus syntax colours), which forces a STYLE reload mid-list.
- [ ] **Step 2:** Run `make test-create`. Expected: PASS before the change, because text still goes through PIXELS.
  It is the guard for this task.
- [ ] **Step 3: Implement** `dl_text.HC`.
- [ ] **Step 4:** Run `make test-create`, `make test-desktop` and `make test`. Expected: PASS, with every replay screen
  equal.
- [ ] **Step 5:** Commit "Draw LIBKIT text on the GPU with the tile program".

### Task 8: Measure, log and record the decision

**Files:**
- Modify: `archive/research/perf-log.md`: a "LIBKIT draw commands" section with `make bench-create` before and after,
  and sampled per-notch profiles of CREATE and GUI2.
- Create: `docs/adr/NNNN-libkit-draw-commands.md`, recording the decision, the rejected approaches from the spec and
  the never-refuse and expose rules.
- Modify: `spec/abi/libgui-v1.md` if anything moved during Tasks 5 to 7.

- [ ] **Step 1:** Run `make bench-create` and the sampled profile. Expected:
  - a code wheel notch costs CREATE plus GUI2 at most 3M cycles;
  - a whole code-view redraw (View, Output twice) costs at most 3M.
  - If either misses, profile, fix within this plan's files, and re-measure. If that fails, report the gap to the
    owner rather than stopping silently.
- [ ] **Step 2:** Write the perf log section and the ADR.
- [ ] **Step 3:** Run `make test-all` once, since the branch is about to be offered for merge. Expected: PASS.
- [ ] **Step 4:** Commit "Log the draw-command results and record the decision".

### Task 9: Refresh the docs so V2 is the only hardware

**Files:**
- Modify: docs, specs and comments that present `emulator_1`, `emulator_2` or "full V2" as current hardware. Find
  them with `grep -rn -e emulator_1 -e emulator_2 -e "full V2" -e "compact display" docs spec system`.

- [ ] **Step 1:** Rewrite each passage so V2, the hardware implementation (`--graphics v2`, the profile once called
  the compact display), is the only current hardware. Mark the other profiles as obsolete where code still selects
  them, rather than deleting their code in this task.
- [ ] **Step 2:** Run `make check` and `make test`. Expected: PASS.
- [ ] **Step 3:** Commit "Describe V2 as the only graphics hardware".
