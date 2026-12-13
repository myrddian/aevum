<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# PIXEL Sprite Studio

PIXEL is a [LIBGUI](../abi/libgui-v1.md) application. It edits indexed game art on
either graphics device. The GUI supplies the first 16 colours of its current theme.
Use FRIENDLY for the palette used by the [game example](../../examples/gui/sprplay.c).
Index zero means transparent. Grid lines, the checkerboard and onion skin appear
only on the editing canvas.

## From artwork to a game

1. Enter `pixel` in the MAIN shell for the four-frame cat in `/WORK/PIXEL.SPR`.
   Once saved, that file opens in place of the starter. To create a blank
   project, use `pixel /WORK/HERO.SPR 32`. Choose 8, 16 or 32 pixels per side
   at creation, default 16. Omit the size when reopening the file.
2. Draw on the base, detail or overlay layer. Click a layer's name to edit
   it and its ON/OFF switch to change its visibility across the animation.
   Click a thumbnail to edit that frame. Duplicate a pose with D, move a
   marked rectangle with X followed by V at its new position, and press
   Space to preview playback. Each added frame inherits the current duration.
3. Press S to save the editable project and T to export the current visible
   artwork. A second T confirms replacement of an existing export. Press Q
   to quit. Save before forcibly closing a pane with the GUI command line.
4. Run `sprplay /WORK/HERO.SPR` for the named project, or
   `sprplay /WORK/PIXEL.SPR` for the cat. Move with the arrows and quit
   with Q. The program reads the project header for frame timing and the
   adjacent `.TIL` file for art. Repeat both S and T after changes so the
   files match. On the guest, open `/DEMO/SPRPLAY.C` to see the game loop.

| Keys | Operation |
| --- | --- |
| P, E, F, L | Pencil, erase, four-connected flood fill, straight line |
| 0–9, swatches, right click | Choose an index, or sample the visible composite |
| M, A | Drag a rectangle, or mark the entire canvas |
| C, X, V | Copy, cut or paste the active cel through the session clipboard |
| H, B, N | Flip horizontally, flip vertically or clear the mark or whole cel |
| Z, Y | Undo or redo a document edit, including layer, timing and frame changes |
| J, D, R | Insert a blank frame, duplicate the current one or delete it |
| [ and ], Space | Step back and forward, start or pause the loop |
| K, I, O | Cycle layers, toggle active layer visibility, toggle onion skin |
| - and + | Decrease or increase current frame duration by 50 ms |
| S, T, Q | Save, export tiles, quit (twice to discard unsaved changes) |

A cel is one layer of one frame. A stroke is one of the 16 undo steps.
Copy publishes both PXL8 and rectangular hex text. Paste starts at the
mark or last grid position and shifts inward as needed to fit the whole
rectangle. The clipboard survives quitting the editor. For an older
16×16 `.PX` file, copy the picture and paste it into a new project. Saving
the original preserves the single-layer [hex format](../abi/libgui-v1.md#session-clipboard).

## Project format

An SPR1 file has this 24-byte header. All words are unsigned little-endian
32-bit integers.

| Byte offset | Contents |
| --- | --- |
| 0 | Four ASCII bytes `SPR1` |
| 4 | Square side in pixels, 8, 16 or 32 |
| 8 | Frame count, 1–8 |
| 12 | Visibility mask, bits 0–2 for base, detail and overlay |
| 16 | Eight individual duration bytes. Each used byte holds 1–20 ticks of 50 ms |

Frames follow in timeline order, each containing three complete cels, base first.
Each cel is a top-down, row-major array of `side * side` bytes in the range
0–15, without padding. The whole file is `24 + frames * 3 * side * side` bytes.
The highest visible nonzero index at each position wins. Hidden cels remain
in the project. The palette, selection, cursor and undo history are session state.

## Tile export

Export appends `.TIL` to the full path. The stream contains all flattened
frames in order, with no header. A frame has `(side / 8)²` contiguous 8×8
tiles in row-major order. Each tile has eight rows of four bytes. In each
byte the left index occupies bits 0–3 and the right index occupies bits 4–7.

Use the bytes directly with [gfx_tile_upload](../abi/libgfx-v1.md#scene-and-copper)
or stage them as a [LIBSCENE atlas](../abi/libscene-v2.md#creation-and-residency).
For a zero-based frame number `f`, select tile `base + f * (side / 8)²` and
set sprite width and height to `side / 8` tiles. The exported bytes carry
indices, so a game can choose its own palette bank.

Run `make test-pixel` for the [editor and game test](../../tests/integration/gui/studio.py)
and the [clipboard and legacy file test](../../tests/integration/gui/pixel.py).
<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
