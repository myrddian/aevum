<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0071. Show a 32-bit true-colour raster from VRAM on the compact board

## Context

The compact board shows one packed 8-bit raster. At every blank the scanout unit reads the
front raster page from VRAM, passes each byte through the palette and Copper, and writes
XRGB8888 into one of two MiSTer framebuffers, FB0 and FB1 at `31000000` and `31400000`. The
scaler then shows that buffer. A desktop wants more than 256 colours: anti-aliased text, photo
and icon content and gradients without dithering.

The MiSTer scaler already reads 8 bpp with a palette, RGB565, RGB1555, 24 and 32 bpp from any
DDR address. Its registers are `FB_FORMAT`, `FB_BASE`, `FB_STRIDE`, `FB_WIDTH` and `FB_HEIGHT`,
and it copies `FB_BASE` at its own vertical sync. The pixel processor (PP) already writes
32-bit lanes: a numerical word band ([pp-compute](../../spec/graphics/pp-compute.md#numerical-bands))
returns four masked words per group, and `ENDB` stores them through the band store into VRAM.

The owner's direction for this step: the PP draws the true-colour picture directly in the
scaler's native format, nobody converts pixels at scanout, the blitter and the Copper are not
used in true-colour mode, the 8-bit mode stays exactly as it is, and the hardware stays
capable but simple. 32 bpp comes first. 16 bpp is deferred.

The starting proposal put the true-colour buffers in the FB windows. That needs a second
write path: the band store would have to address areas 1 and 2, the blitter and fabric would
carry an area for word writes, the DDR bridge would accept masked single words in both windows
with its own bounds, and a framebuffer front index would have to stay in step with the raster
pair's front index that the command processor (CP) resolves roles against. Each part is
small, but together they touch the CP, blitter, fabric, bridge and scanout, and they add a
second notion of "back page". A raster page in VRAM needs none of it.

## Decision (owner direction, 2026-12-19)

1. **The true-colour raster lives in VRAM.** RASTER (`F005C010`) gains a FORMAT field in bits
   2:1: 0 is the indexed raster, 1 is XRGB8888. Bit 0 keeps choosing 640 × 480 or 1024 × 768.
   Values 2 and 3 of FORMAT are reserved (RGB565 is deferred), so a RASTER write above 3 is
   refused with Value as today. The reference V2 machine keeps refusing values above 1.
   Capability bit 5 of F005C370 advertises the format.
2. **The scaler reads the front page itself.** With FORMAT 1 a raster page holds
   `width × height` little-endian words `0x00RRGGBB` (bytes B, G, R, X) with a stride of
   `4 × width`. A page reserves 3,145,728 bytes in both resolutions, as an indexed page
   reserves 786,432, and starts on a multiple of 4,096. The scanout unit programs
   `FB_FORMAT` 32 bpp BGR (`10110`, as for composed frames), `FB_BASE` = VRAM base plus the
   page address, `FB_STRIDE` = 2,560 or 4,096 and the usual size. It reads and writes nothing.
3. **The PP writes the back page through the existing band store.** A true-colour frame
   draws numerical word bands (`BANDS` format 3) whose target has the raster back role. Two
   CP refusals go: a numerical target may have the raster back role, and a numerical band may
   hold any number of `DRAW`s at any position. Each `DRAW` is clipped to the band in elements,
   as an indexed draw is clipped in pixels, and writes only its active lanes. `DRAWD` stays
   refused, a numerical program still ends in one `RESULT` and cannot use `OUT` or `DST`, and
   the band buffer is still not cleared (ruling C5): software covers each band. No PP, blitter,
   fabric or bridge logic changes.
4. **Presentation keeps the raster pair.** Publication flips the raster front index exactly as
   for indexed frames, and the frame descriptor names the pages. At a blank in true-colour mode
   the scanout unit does not compose. When the shown page, format or resolution changes it
   takes the new `FB_BASE` at the next rising scaler blank and reports completion when that
   blank ends, the protocol composed frames already use. When nothing changed it does
   nothing. Palette, Copper and display Copper selections have no effect in true-colour mode.
5. **Containment is unchanged.** Every PP write still reaches DDR through area 0, built from
   the VRAM base and a 21-bit word, so it cannot leave the 16 MiB VRAM window. The FB windows
   keep their full-packet rule. The display guard now covers the page the scaler may still be
   reading: in true-colour mode it holds checked writes to the previously shown 3 MiB page from
   the blank until the scaler has switched, in place of the shown 768 KiB page during
   composition. A write there waits, so a frame that starts at publication cannot tear the
   picture still on screen.
6. **Mode switching.** RASTER is written while the device is stopped and idle, as before. The
   blank after the write applies it: going to true colour, the scaler switches to the VRAM page
   at its next blank; going back, composition resumes into the FB windows and flips as usual.
   Software rebinds its frame descriptor and surfaces in the same step, since the page size
   and the band formats differ.
7. **LOST.** Nothing new can fault. True-colour scanout makes no memory request, so it cannot
   raise a scanout fault, and the band store's faults are the engine faults of ADR 0070. After
   LOST the scaler keeps showing the current page, and `g2_restore` sends the session again.
8. **Reference model and emulator.** The C model reads FORMAT from RASTER, sizes raster pages
   from it in validation, composition and the display mask, accepts the two relaxed numerical
   band rules and reports the capability. The emulator's composed picture is the front page's
   words, which is exactly the buffer the scaler shows.
9. **Software.** LIBG2 opens a true-colour session with `CONS32_G2_TRUECOLOUR` and draws in raw
   list mode with `g2_tc_fill` and `g2_tc_blit`, each one word band over its own rectangle so a
   single `DRAW` covers the band. A gradient is a blit that repeats one row of words, and text
   is drawn by the program into a 32-bit asset from the console font and blitted. A demo,
   TRUECOL, shows them.

## Area and timing expectation

The scanout unit gains a 24-bit shown base, a format bit and a base comparator. The control
unit gains a 24-bit previous base and a second guard size. Two CP refusals are removed. The
expectation is under 100 ALMs and no new DDR traffic; composition traffic disappears in
true-colour mode. The seed 6 refit records the measured change.

Measured at seed 6 against the MMU build: 37,788 ALMs against 37,970 and 34,590 registers
against 34,508, so the change is inside placement noise. Memory and DSP use are unchanged. Every
CONS-32 clock meets timing, and the device isolation rows are the same 32. Two one-endpoint
setup paths inside the MiSTer scaler on the HDMI clock miss by 0.062 and 0.022 ns. The MMU
build met timing at seed 6 but missed the same scaler path by 0.058 ns at seed 5.

## Deferred

- **RGB565 (16 bpp).** It needs no new datapath. The PP packs 5-6-5 with `SHR`, `AND` and `OR`
  and stores numerical halfword bands, and the scanout unit programs `FB_FORMAT` `10100`
  (little-endian `RRRRRGGGGGGBBBBB`) with a stride of `2 × width` and 1.5 MiB pages. The cost is
  one more FORMAT value, a stride and format multiplexer in the scanout unit (estimated under
  20 ALMs) and one more set of LIBG2 programs. Blending would need `DST` in numerical
  programs, which is a new read path, and is not proposed.
- The desktop GUI port to true colour. It should keep each window's last image in a 32-bit
  asset, redraw only damaged rectangles in both pages, and composite with blits.
- Sprites (`DRAWD`) and blending in numerical bands, the blitter and Copper in true-colour
  mode, FB-window buffers for true colour, and text drawn by the PP from the 1 bpp atlas.

## Consequences

- **Specifications.** [Peripherals v14](../../spec/devices/mmio-v14.md) gains the FORMAT field
  of RASTER and capability bit 5. [Compact V2](../../spec/devices/mister-compact-v2.md)
  describes the true-colour display. [PP compute](../../spec/graphics/pp-compute.md#numerical-bands)
  drops the single-draw and role rules for numerical bands. [LIBG2](../../spec/abi/libg2-v1.md#true-colour)
  gains the open flag and the `g2_tc_` calls.
- **Snapshots.** RASTER is already saved as a word, so no new snapshot payload is needed.
- **Tests.** An RTL test draws a true-colour frame with overlapping and unaligned draws and
  checks every VRAM byte, the scaler registers, the guard of the previous page and the switch
  back to the indexed raster. Model tests cover the register, the page size, the relaxed
  bands and the composed picture.
