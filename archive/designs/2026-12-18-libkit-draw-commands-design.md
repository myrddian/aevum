# LIBKIT draw commands: the desktop draws for the toolkit

<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

**Status:** design, 2026-12-18. Follows the CREATE partial-redraw and pixel-scroll work
(`archive/research/perf-log.md`, "CREATE partial redraws" and "CREATE code scrolling by moving pixels").

## Why

The CPU is too slow to draw a GUI pixel by pixel. After partial redraws and pixel scrolling, one
wheel notch in CREATE's code view still costs about 10M cycles, more than half a second at 16 MHz:

- **CREATE, about 4.8M:** about 2.5M drawing glyphs and fills (LIBKIT's `glyph_whole` costs about
  2,000 cycles a character), and 0.8M moving 343 KB of rows.
- **Desktop (GUI2), about 5.2M:** about 2.2M copying the presented 816 x 477 into its own surface
  and uploading it to video memory.

The desktop must manage and composite the screen anyway, and V2 has graphics hardware that can
fill, copy and draw text from a font atlas without the CPU touching each pixel. The owner chose a
**hybrid**: LIBKIT keeps owning its controls, but instead of pixels it sends the desktop a short
stream of **draw commands**, which the desktop executes on the GPU into the window's image.

## Goals

- LIBKIT's text, fills and scrolls reach the screen without CPU work per pixel, in the app or in
  the desktop.
- Every LIBKIT control speeds up at once: the code view, List, Tree, Tabs, StatusLine, IconBar,
  buttons and dialogs. Apps that only use LIBKIT's canvas calls need no change.
- Targets, measured with `make bench-create` and sampled profiles on V2, the only hardware (`--graphics v2`;
  the `emulator_1` and `emulator_2` profiles are obsolete and may use the software path):
  - a code wheel notch costs CREATE plus the desktop at most 3M cycles, against about 10M now;
  - redrawing the whole code view costs at most 3M, against about 14M now.
- The screen looks exactly as it does today: GPU output equals LIBKIT's CPU drawing byte for byte.

## Non-goals

- Desktop-hosted controls, where the desktop owns a list or a text grid and the app only sends data
  (the other approach below). It can come later on top of this.
- New drawing features: no new fonts, antialiasing or alpha.
- Speeding up programs that draw their own pixels without LIBKIT (PIXEL, the cartridges, Logo).

## Anti-goals

- Any visible difference from today's rendering, on any display profile.
- Breaking the V1 desktop, the V2 (MiSTer) display, tiled frames, or older clients: every
  one keeps working, if not faster.
- A protocol that makes apps rewrite their drawing code.

## Constraints

- **Graphics hardware.**
  - V2 command lists execute as if in order (`spec/graphics/command-list-v1.md`, "Sequential
    equivalence").
  - Transfers include `COPY` within VRAM, overlap-safe like memmove, and `FILL`.
  - The pixel processors (`spec/graphics/pixel-processor-v1.md`) run small programs into band
    targets. V2 already draws terminal text with one such program
    (`system/gui/tile_text.HC`): an 8 x 16 font in a 4 bpp atlas, a tile map, `KEY` and `REMAP`
    with up to 16 fg/bg colour pairs a draw, placed at any pixel offset.
- **Text on `emulator_2` (obsolete).** That profile draws terminal text with a hardware glyph plane, which is
  screen-wide, locked to the 8 x 16 screen grid and above everything. App windows will not use it:
  intra-window overlays such as tooltips and dialogs would have to cut holes in it.
- **Ordering.** `core_upload` writes video memory at once, while frame commands run later. Pixels
  that must land between commands go through a staging buffer and a `draw_copy` in the frame, as
  `PackPatch` does (`system/gui/staging.HC`).
- **Code rules.** C99 subset for LIBKIT and LIBGUI, HolyC for the desktop, and the project's file
  and function size limits. gui.v1 changes go in `spec/abi/libgui-v1.md`. A protocol of this weight
  gets an ADR in `docs/adr/`.

## Approaches

1. **Draw commands (chosen).** LIBKIT records its canvas calls as commands. The desktop runs them
   on the GPU into the window's texture, and runs the same commands in software where it has no GPU
   path.
   - Every control and every app gains at once.
   - The CPU drawing path stays as the reference and the fallback.
   - Cost: a new gui.v1 command stream and a command interpreter in the desktop.
2. **Desktop-hosted controls.** The desktop owns elements such as a text grid, list or tree, and
   apps send data.
   - Scrolling, hover and selection could happen without waking the app, which fits the WPS object
     direction.
   - Rejected for now: controls would live in two places, and each kind needs its own protocol.
3. **Desktop-side scrolling only** (a `GUI_SCROLL_RECT` request). Started, then dropped:
   - it saves only the desktop's upload of a scrolled view, about 2M of 10M;
   - its copy primitive is part of approach 1 anyway.

## Design

### Protocol: gui.v1 type 17, draw

- **The buffer.** LIBGUI gives each pixel window one more shared allocation, a command buffer of
  16 KiB, made on first use. A request names the window by its current handle and gives a
  `KSharedRange` of the buffer's used words.
- **Replies.** The desktop reads and executes the commands before it replies, so the client can
  reuse the buffer at once, as with present rectangle. It replies 0 on success and `KERR_INVALID`
  for a bad list.
- **Supported for life.** A desktop that knows type 17 accepts lists for every window, for the
  window's whole life, through the GPU path or the software path; it never refuses one later
  (after a loan, a move to a tiled frame or a GPU failure it switches paths, not the client). Only
  an older desktop refuses, with `KERR_INVALID` to the first list, before the window has drawn
  anything with commands. LIBKIT then uses pixels and presents for the window's lifetime, so it
  never switches modes mid-life.
- **Long steps.** A step whose commands do not fit in 16 KiB goes as several lists. Every list but
  the last sets a *continues* flag in the request: the desktop runs each at once but composites
  the window's screen area only after the last, so a step never shows half done.
- **Commands.** Each is a header word (opcode and word count) and its operands, in window
  coordinates. The first version has:

| Command | Operands | Effect |
| --- | --- | --- |
| `CLIP` | x, y, w, h | Later commands draw only inside this rectangle, clipped to the window |
| `FILL` | x, y, w, h, index | Fill with a palette index |
| `STYLE` | k, fg, bg | Colour pair k, 0 to 15, for the following `TEXT` commands |
| `TEXT` | x, y, count, then count (char, style) byte pairs | 8 x 16 glyphs left to right from (x, y), glyph cells exactly as `kit_text` draws them |
| `COPY` | sx, sy, w, h, dx, dy | Copy a rectangle of the window's image within it, overlap-safe |
| `PIXELS` | x, y, w, h | Take these pixels from the client's writable page, as present rectangle does |
| `KEYED` | x, y, w, h, key | As `PIXELS`, but bytes equal to key leave the image as it is |

- **Presentation.**
  - A list ends a client step: the desktop shows its results at its next frame, as it does for a
    present.
  - `PIXELS` takes its place in the order: pixels drawn after an earlier `FILL` land after it.
  - Apps that do not use LIBKIT keep `GUI_PRESENT` and `GUI_PRESENT_RECT` unchanged.
- **Losing the image.** The window's image now lives only in the desktop's video memory. When the
  desktop loses it (a graphics epoch change, a loan restore, a texture that cannot be restored), it
  posts a new event word, **expose** (type 0x0F), and LIBKIT redraws the whole window. The desktop
  sends expose only to windows that have sent a draw list, which it marks on the pane, so older
  clients never see the new word.

### Desktop: running a list

- **GPU path.** A window on DESKTOP with a texture, on V2 and on the obsolete `emulator_2` profile, runs the
  list into its texture inside the frame draft:
  - `FILL` is a `draw_fill`, clipped.
  - `COPY` is a `draw_copy` within the texture.
  - `PIXELS` uploads the rows into a staging buffer, then `draw_copy`s them into the texture.
  - `TEXT` writes tile-map entries for its glyphs into a staging map, two 16-bit entries a glyph
    as `TileUpdate` does. It loads the styles into the remap table and draws the run's rectangle
    with the tile program, at the run's pixel offset, into a band target over the texture.
- **Software path.** Everywhere else (the V1 desktop, tiled frames, a window without a texture,
  or after a GPU failure), the same commands run in software into the desktop's surface, followed
  by the usual patch upload. The software executor is the reference: it reuses LIBKIT's own
  drawing code, built into the desktop as C, so both paths draw the same bytes.
- **Composition.** After a list, the desktop damages the window's affected screen area as an
  upload does now, so the frame recomposites it from the texture.
- **RAM copy.** On the GPU path the desktop stops keeping a full RAM copy of the window: the expose
  event replaces it for recovery. On the software path it keeps one.

### LIBKIT: recording instead of drawing

- **The canvas.** `KitCanvas` gets a recorder.
  - `kit_fill` emits `FILL`.
  - `kit_text` emits `STYLE` as needed, then `TEXT`.
  - `kit_bevel` emits its fills.
  - The step's clip emits `CLIP`.
  - `kit_icon` and anything else drawn pixel by pixel draws into the writable page and emits a
    command for its bounds. The page under fills and text is stale in command mode, so a drawing
    that leaves gaps, such as an icon's index 0 or a disabled icon's skipped pixels, first fills
    its bounds in the page with a key byte and emits `KEYED`: the gaps keep what the commands
    before it drew. An opaque drawing emits `PIXELS`.
- **Direct pixel writers.** A class that writes `canvas->pixels` itself, as CREATE's map and art
  views do, calls a new `kit_canvas_pixels(canvas, rect, keyed)` to say so, which emits `PIXELS`,
  or `KEYED` with the page's area prefilled with the key when the drawing does not cover every
  pixel.
- **Scrolling.** `kit_window_scroll` emits `COPY` and damages the uncovered band. The client no
  longer moves its own page.
- **Paint.** `kit_window_paint` records the damaged rectangles, then sends one list per step in
  place of present rectangles.
- **Pixel mode.** A window whose desktop answered "not supported" draws and presents exactly as
  today, and so does the in-memory canvas the LIBKIT probes use. Both stay as the reference.

### What stays as it is

- The damage rules, `kit_damage` and `kit_scroll`'s meaning, the theme roles, the 8 x 16 software
  font, the event words other than the new expose, and every other gui.v1 request.

## Plan shape

1. **Spike, thrown away afterwards.** In the desktop, draw one 100-glyph `TEXT` row with the tile
   program into a floating window's texture, on V2 and on the obsolete `emulator_2` profile. Measure the
   desktop's CPU cycles and the frame's GPU cost, and compare with LIBKIT's software glyphs (about
   200K cycles a row).
   - Go: under 20K CPU cycles a row and a frame that still fits, judged per profile.
   - The 3M targets apply to V2, the profile `make bench-create` runs. If V2 fails and `emulator_2`
     passes, stop and come back to the owner with the numbers before going on.
     If only `emulator_2` fails, it keeps the software executor for `TEXT`.
2. Protocol, the LIBGUI call, the software executor and LIBKIT's recorder. Correct everywhere and
   not yet faster; every probe and replay stays identical.
3. GPU `FILL`, `COPY` and `PIXELS`, and expose recovery.
4. GPU `TEXT`.
5. CREATE's direct pixel writers say so, then measure, log in `archive/research/perf-log.md`, and
   write the ADR.

## Verification

- **Probes in both modes.** The LIBKIT probes keep their in-memory checks. Each window probe also
  runs with draw commands, and the composed screen region, read through the machine's tools, must
  equal the pixel-mode result.
- **Screen replays.** The CREATE replays used for the partial-redraw and scroll work (hover,
  tooltip, code, tree, map and tabs; wheel, keys, Page Down and scroll bar on a 120-line file)
  become tests under `tests/gui/`. They must give the same screens with commands as without.
- **Profiles and suites.** `make bench-create` and sampled profiles measure the targets. All of
  `make test`, `make test-libkit`, `make test-create` and `make test-desktop` pass, on both display
  profiles where the suites cover them.

## Left to the builder

- Opcode numbers and word layouts.
- How the staging buffers and the tile map are sized and shared between windows.
- Batching several `TEXT` runs into one tile draw.
- Exactly when the desktop gives up on the GPU path for a window.
- Whether the software executor shares LIBKIT's source files or a copy of them.

## Calls I made (to check)

- Commit the staged client-side scroll and damage-merge work first, as its own change: it is
  correct and measured, and `kit_scroll` keeps its meaning here.
- The `emulator_2` profile's hardware glyph plane is not used for app windows.
- The desktop drops its RAM copy on the GPU path and relies on expose for recovery.
- The command buffer is a separate 16 KiB allocation, not part of the image allocation, so that
  `GUI_SURFACE` resizes leave it alone.
- A spike gates the rest, judged per profile, with the targets on V2.
- Pixels with gaps use a keyed command rather than an icon atlas; an icon command can come later.
- Long steps go as several lists with a *continues* flag, so the screen never shows half a step.
- A desktop that knows draw lists never refuses one mid-life; only older desktops refuse, at the
  first list.
- Expose goes only to windows that have sent a draw list.
