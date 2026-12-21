# TERM: a LIBKIT terminal with a smooth font

2026-12-19. Status: draft for the owner's review, with the owner's answers to the builder check.

## Intent

The desktop's console windows still look like the old text-mode GUI: a bevelled frame, 1-pixel rules
and a scroll bar drawn in 8×16 text cells, which does not line up with LIBKIT's pixel scroll bar and
does not look like it. The owner wants SHELL, and every other console window, to look like a modern
terminal such as iTerm2: text to the window's edges, no bezels, the toolkit's own scroll bar, and a
smooth (anti-aliased) font. The owner chose to build this as a terminal application on LIBKIT, so
that console windows use the toolkit instead of a second, desktop-drawn copy of its controls.

The model underneath does not change. A virtual console (ADR 0027) is the terminal's screen buffer
and input queue, as a pty and its screen are for iTerm2. SHELL, Lisp and the other text programs
keep writing to their console exactly as they do now. TERM is a new view of a console.

## Goals

- **TERM**, a LIBKIT program (`/BIN/TERM`, C99 subset), that creates a virtual console, starts a
  program on it (SHELL by default, or the path and arguments it is given), shows the console and
  sends it the keyboard.
- **Every console window the desktop opens is a TERM window:** the boot SHELL, a new pane, the
  command line's commands, saved commands, Files (`/BIN/LS`), the Listener and the inspector's Lisp
  Listener, documents opened in `/BIN/EMACS`, and console programs the desktop starts for objects.
- **The look:** the console's text fills the window body, inset by a small even margin in the body
  colour, with no bevel and no rules. The window keeps the desktop's title strip (it is how windows
  are moved, sized and closed). A LIBKIT `ScrollBar` sits at the right edge.
- **Scrollback:** the wheel and the scroll bar move through `ConScrollback`'s history. Output that
  arrives while reading history keeps the view where it is, as the desktop does today
  (`scrollback.HC`); typing returns to the live screen.
- **A smooth font:** a new 8×16 monospace face with 16 levels of coverage per pixel, drawn by the
  V2 GPU's tile program from a tileset in VRAM. The classic 8×16 font stays and can be chosen from
  TERM's View menu, per window.
- **Copy and paste** through the desktop clipboard: select with the pointer, Copy and Paste in the
  Edit menu and on Ctrl+Shift+C / Ctrl+Shift+V (see the calls below).
- **Resize:** a resized window resizes its console with `ConResize`, as a text pane does now.

## Non-goals

- Tabs, split views inside one TERM window, profiles.
- Proportional text, fonts in sizes other than 8×16, true colour. (The tile program places glyphs
  on an 8-pixel grid; other cell sizes in steps of 8 are possible later.)
- New console semantics: no escape sequences, no new attributes. TERM shows what the grid holds.
- A font picker beyond Smooth and Classic.

## Anti-goals

- **Losing the only shell.** If TERM cannot start (missing, out of memory, out of panes), the
  desktop falls back to today's text pane, so a shell is always reachable. The text pane is kept
  for that and for the rescue console until TERM has proved itself; retiring it is a later step.
- **Typing that feels slower than today.** A key's echo must reach the screen no later than in a
  text pane.
- **Breaking full-screen programs.** A graphics program run from SHELL borrows the screen through
  the kernel's lend events on console 1 (`fullscreen.HC`), whichever window shows its console.
  That must keep working inside TERM, including `run` and `&`.
- **Breaking the tests' view of consoles.** Tests read consoles with MCP's `console_cells`, which
  reads the kernel grid and is unaffected. Tests that read glyphs off the screen (`glyph_read`, the
  tests' glyph matcher) must keep passing, by using the Classic font where they read glyphs or by
  learning the smooth one.
- **Orphans on console 1** (ruling R11, 2026-12-19). A TERM that is killed or crashes cannot end its
  program's tasks, which the kernel moves to console 1; the desktop ends them for every TERM it
  started (`system/gui/task_tree.HC`), but a TERM started by hand from a SHELL is not covered, and
  its tasks land on console 1 as any freed console's do (ADR 0027).

## Constraints

- V2 (`--graphics v2`) is the only hardware. The raster is 8 bits per pixel, indexed.
- LIBKIT and TERM are written in the C99 subset; GUI2 in HolyC. Coding standard limits: files warn
  at 400 lines and fail at 450, routines fail at 100 lines, lines at most 120 columns.
- Outside material follows `docs/provenance/sources.md`: record its exact source and licence first.
- Measurement is by bench and sampled profile, not tests (perf is measurement).
- Targets, on V2 in a full-height 80-column window:
  - a typed character's echo: no more GUI2 + TERM cycles than a text pane's;
  - one line of output that scrolls the screen: at most 1M cycles (a `kit_scroll` copy and one row
    of text);
  - a whole-window redraw (resize, theme, Page Up in history): at most 3M cycles, as for CREATE's
    code view;
  - a flood of output (a long `ls` or a file printed whole): measured against a text pane and
    logged; TERM may coalesce rows that changed between two frames instead of drawing each.

## Approaches

| Approach | Gain | Cost |
| --- | --- | --- |
| **A LIBKIT Terminal app (chosen)** | One scroll bar implementation, the toolkit's menus, the smooth font can reach any LIBKIT program later through draw lists | Output must be recorded and sent as draw lists; the desktop's tile-map scrolling is no longer used for these windows |
| Restyle the desktop's text panes | Keeps the cheapest scrolling path | The scroll bar is drawn twice, in HolyC and in LIBKIT, and can drift apart again, which is the present complaint |
| Desktop draws the text, LIBKIT draws the frame and bar | Fast text, real bar | Two programs compose one window; the protocol grows for little gain |

The owner picked the Terminal app (2026-12-19), because the shell is meant to use the toolkit.

## The design, as decided

### TERM

- A LIBKIT window in lists mode. Its view is one custom object, `TermView`, plus a `ScrollBar`.
- Each step it asks `ConRows` for the rows that changed since its last read and records only those
  rows as `DL_TEXT` runs. When the ring's top moved by k rows and the view is live, it shifts the
  kept rows with `kit_scroll` (a `DL_COPY`) before drawing the new ones, as CREATE's code view does.
- History rows come from the owner-only `ConScrollback` mapping.
- Keys and characters TERM's view receives go to the console with `ConPush`; TERM keeps for itself
  only its menu shortcuts and the history keys while reading history.
- The cursor is read with `ConCursor` and drawn as a block in the cursor colour.
- TERM ends when its program ends, after showing the exit status in its status line for as long as
  the desktop's text panes keep a retained status today (`console_service.HC`).

### How the desktop opens console windows

`CommandOpen`, `PaneSplit` for a new pane, the boot shell (`gui.HC`, `frame.HC`) and the object
actions start `/BIN/TERM` with the program's path and arguments instead of a text pane. TERM's
window is a shared (LIBKIT) pane in the same tiling and frames as a text pane, so splitting, focus
and frames behave as before. The fallback to a text pane is described under Anti-goals.

### The GPU path in every frame

Today a draw list reaches the GPU tile program only for a window on the DESKTOP frame (`GpuReady` in
`draw_gpu.HC` requires `ON_DESK`); every other frame takes the desktop's software path, and the GUI
boots into the tiled MAIN frame unless `DESKTOP=ON`. The owner decided (2026-12-19) that the GPU path
runs in every frame, so TERM is smooth and meets its targets in tiled frames too. That extends
ADR 0067, which gets an amendment (or a new ADR) saying so. The software path stays for what it is
today besides that: a window with no texture, a lent screen, recovery. On it, Smooth glyphs are
thresholded at 8/15, as in LIBKIT's pixel mode, and ADR 0067's rule that both paths give the same
pixels holds for Classic only.

### Fonts in draw lists

- `DL_STYLE k fg bg` gains a font: bit 7 of the style's slot byte, 0 Classic and 1 Smooth (the
  encoding is the builder's, within the existing command's size if it fits, otherwise a new
  command `DL_FONT`). Each style slot names its font, so one list can mix them.
- GUI2 holds both tilesets in TRAM. Classic glyphs use two nibble values as today. Smooth glyphs use
  all 16: nibble n is coverage n/15.
- **Rulings R7b and R8, 2026-12-19** (replace the nearest-colour rule): GUI2 reserves palette
  entries 16–30, which nothing else loads (theme 0–15, sky 32–63, workstation art 64–95, shadow
  tints 96–255), as a pool of shades for five (fg, bg) pairs, three entries each at 1/4, 2/4 and 3/4
  of the way from bg to fg (integer RGB); entry 31 is unused. Clients must not use 16–30 in their
  images. A smooth style's bank maps the 15 coverage nibbles evenly onto 5 levels: bg, the pair's
  three shades, fg. Since the palette is global, a pair is never taken from a window that may still
  show it (R8): each pane keeps a mask of the pairs its lists drew with, cleared when its texture is
  drawn again whole from the GUI's copy (GpuStart: the first list after an expose, a resize, a loan)
  and ignored once the pane closes; a pair is free only when no open pane holds it. A pair that
  finds no free entries, and a style whose fg or bg is itself 16–30, draws thresholded (fg at
  coverage 8/15 or more, else bg), never a nearest-colour guess. The shades are rewritten from the
  loaded RGB on every palette load, so a theme change and the restore after a loan update them.
  Under a window shadow, still or moving, a shade takes the tint of its pair's bg (1/4, 2/4) or fg
  (3/4), so shadowed text darkens like the rest of the window, without anti-aliasing.
- In pixel mode (a canvas with no list) LIBKIT draws Smooth glyphs from the same coverage data,
  thresholded at 8/15, so pixel mode stays exact for Classic and close for Smooth.
- `spec/abi/libgui-v1.md` (type 17) and `system/drawlist/drawlist.h` document the font bit.

### The smooth font

- An 8×16 monospace face covering the same characters as `assets/font8x16.txt` (ASCII, the smiley,
  CP437's shades, box drawing and blocks), with 4-bit coverage per pixel.
- Stored in the repository as text art with 16 levels, converted at build time by a tool beside
  `tools/fontgen`, and loaded by GUI2 into TRAM next to the classic tileset.
- **Source (owner, 2026-12-19):** an existing monospace face under the SIL Open Font Licence,
  rendered once to 8×16 with 16 coverage levels by an authoring script kept in `tools/`, whose
  output (the text art) is committed. The build does not rasterise fonts and needs no font library.
  The face's exact name, version, URL and licence are recorded in `docs/provenance/sources.md` before
  it is used, and the OFL text ships beside the text art. A face with a Reserved Font Name must not
  carry that name once modified (rendering counts), so the builder picks a face without one, or
  names the result differently. Which face is the builder's call, aiming for clear 8×16 shapes.

### Tests and measurement

- A `make test-term` suite: TERM starts SHELL, a typed command's output appears (read through
  `console_cells`), the wheel and bar move through history, resize changes the console size, copy
  and paste round-trip through the clipboard, a full-screen program run from SHELL in TERM borrows
  and returns the screen, and the desktop falls back to a text pane when `/BIN/TERM` is missing.
- Probes for the font bit in `dl_check`/`dl_run` and for LIBKIT's thresholded Smooth glyphs.
- A bench (`make bench-term`) for echo, one scrolled line, a whole redraw and a flood, against a
  text pane; results in `archive/research/perf-log.md`.

## Left to the builder

- `TermView`'s internals, how selection is shown, the exact margin (a few pixels, even on all sides).
- How many rows TERM coalesces per frame under a flood.
- The font bit's exact encoding, and whether `DL_STYLE` can carry it.
- The order of the work, with the font and draw-list change able to land before TERM, and the GPU
  path in every frame able to land before both.

## Calls made in writing this (the owner may overrule)

- **Smooth is TERM's font, not yet the toolkit's.** TERM starts in Smooth; View switches a window to
  Classic; the choice is per window and not remembered. Menus, labels and other LIBKIT programs keep
  Classic. The draw-list font bit lets any program use Smooth later, which is a separate decision.
- **Copy is Ctrl+Shift+C and paste Ctrl+Shift+V,** as Linux terminals do, besides Edit's items.
  Plain Ctrl+C and Ctrl+V go to the console program. TERM tracks Ctrl and Shift from their key
  presses (HID 224/228 and 225/229), as CREATE tracks Ctrl, so no change to `KitEvent` is needed.
- **`gui_console_open` stays a text pane.** Only a test client uses it, and it hands the caller the
  console, which TERM must own (`ConPush` is owner-only). It moves to TERM when its contract is
  revised.
- **Input the desktop types for a program** (the object Listener's Lisp form, pushed with `ConPush`
  today) is passed to TERM instead, which pushes it once its console is up; the builder picks how
  (an argument or a message).

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
