<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CREATE game studio for Graphics V2

Run `make run-gui`. Click CREATE for the default C project or enter
`create QUEST lisp` in the floating shell. The editor opens
on a map with five gems. Press F5 to play. Move with the arrow keys or WASD.
Pick up a gem to hear the synth. Press Q to return, then F1. Change
`(defparameter *x* 1)` to `(defparameter *x* 2)`, press F5 again and take
one step right. Your character now starts next to the first gem.

The launch target uses a volatile image. For a persistent disk, build
`build/gui-v2.img`, `build/cons32-desktop` and `build/kernel.c32n`. Copy
the image once to a new file and use that file for subsequent launches.

```sh
cp -n build/gui-v2.img games.img
build/cons32-desktop --graphics v2 --disk games.img build/kernel.c32n
```

## Projects

| MAIN command | Source | Play outside the editor after F5 |
| --- | --- | --- |
| `create` | `/WORK/GEMRUN/GAME.C` | `/WORK/GEMRUN/PLAY` |
| `create ROBOT hc` | `/WORK/ROBOT/GAME.HC` | `/WORK/ROBOT/PLAY` |
| `create QUEST lisp` | `/WORK/QUEST/GAME.LSP` | `/SYS/LIB/LISPCART /WORK/QUEST` |

Use `create NAME` to reopen any project. Names allow up to 24 letters,
digits, underscores and hyphens. A new project starts in C unless you
specify `hc` or `lisp`. A project contains one source file and `WORLD.DAT`.
CREATE checks both file stamps before saving. The C and HolyC32 build
reserves `GAME.O` and `PLAY` as generated files. A successful build can
reuse PLAY after a map or asset change in the same editor session.

Distribute PLAY and WORLD.DAT together for a compiled game, or GAME.LSP
and WORLD.DAT for a Lisp game on a system with LISPCART. All three run
native guest code with normal task privileges. Open only trusted projects.
F5 starts the game on a private virtual console. Its first task owns that
console's input. CREATE leaves the compositor's console foreground unchanged
so the GUI receives the graphics loan and return events. Q or Escape returns
to the studio, which frees the console after the game exits.

A game must return from each update for the runtime to handle Q and Escape.

## Workspace

| Tab or command | How to use it |
| --- | --- |
| F1 Code | Click to place the caret. Arrows, Home, End and Page Up/Down navigate. Ctrl+C and Ctrl+X act on the line, Ctrl+A selects the whole buffer, Ctrl+V pastes clipboard text, Ctrl+Z undoes. |
| F2 Map | Pick a swatch or press 0–F. Drag to paint, right drag to erase, Z to undo a stroke. |
| F3 Art | Choose the target sprite bank or first tile. Type a guest path and click Load Sprite, Load Tiles or Load Music. No Music clears the score. |
| F4 Log | Inspect the latest compiler, linker or Lisp diagnostics. Return with F1. |
| F5 Run | Save, build and lend the display to the game. Q or Escape returns to the editor. |
| F6 Save | Write the project. Ctrl+S also saves. Escape closes the editor, twice to discard edits. |

The source limit is 8,192 ASCII bytes including tabs and LF. Syntax
highlighting recognises comments, literals, keywords and function calls.
Code has 12 undo steps, the map has 16. Art imports replace the selected
asset and take effect immediately in the editor. Save or run to embed them.
Original art files stay independent.

## Make your own art and music

- Save a character with [PIXEL](pixel-v1.md). In CREATE select SPR 0,
  type `/WORK/PIXEL.SPR` and click Load Sprite to replace the hero.
  Each of four banks takes an 8, 16 or 32 pixel square with up to eight
  frames. Visible layers flatten in order. Colour zero is transparent.
- Draw an 8×8 animation in PIXEL. Select tile 5 in CREATE and load the
  SPR as tiles. Each frame fills one consecutive swatch. A packed
  `.TIL` export also works, starting with its first 32-byte tile. The
  entire import must fit through tile F.
- Save a loop with [MUSIC](music-v1.md). Type `/WORK/TUNE.MUS` in Art
  and click Load Music. Voices 0–3 play the imported score and voice 4
  handles game effects when sound is available.

## Game API

Define `void update(void)` with [cart.h](../../system/create/cart.h) in C
or HolyC32, or `(defun update () ...)` in Lisp. The map is 20×15 cells.
Each cell spans eight pixels in a 160×120 coordinate system. The top left
is (0,0). Each game starts from a fresh copy of the saved world.

| C or HolyC32 | Lisp | Result |
| --- | --- | --- |
| `btn(LEFT)` | `(btn :left)` | Held now. Directions are LEFT, RIGHT, UP, DOWN. FIRE is Space. |
| `tap(FIRE)` | `(tap :fire)` | Pressed since the previous update. Lisp input predicates return T or NIL. |
| `ticks()` | `(ticks)` | Completed game frames, starting at zero. |
| `tile(x,y)` | `(tile x y)` | Cell index, or 1 outside the map. |
| `put(x,y,id)` | `(put x y id)` | Replace a cell with 0–15 for this run. |
| `count(id)` | `(count id)` | Number of cells containing the index. |
| `spr(0,0,x,y,-1)` | `(spr 0 0 x y -1)` | Draw slot 0 using bank 0 at pixel x,y. Use slots 0–31, banks 0–3 and a zero-based frame or −1 for automatic animation. Redraw visible sprites each update. |
| `tone(72)` | `(tone 72)` | Play a short synth note at a MIDI pitch. |
| `banner("GO")` | `(banner "GO")` | Centre a persistent label of up to 38 bytes. An empty string clears it. |

See [the Lisp starter](../../system/create/start.lsp) and
[the C starter](../../system/create/start.c) for the complete rules.

## Implementation and file format

The editor uses LIBGUI. Guest CC and LD build the C and HolyC32 games.
LISPCART loads the native Lisp compiler, prelude and conditions, compiles
the project with the normal program cache and keeps the update form rooted
between frames. The game primitives are local to this Lisp executable.
The normal Lisp REPL and its device bindings are unchanged.

The [shared runtime](../../system/create/runtime.c) opens
[CORE](../abi/libgfxcore-v1.md) in 640×480 mode. It expands the art
fourfold and gives [LIBSCENE2](../abi/libscene-v2.md) managed views of
the VRAM atlas and map. It compiles one scene list, updates sprite positions
or records as needed and uploads the map rows spanning changed cells.
A banner appends a LIBDRAW panel and LIBTEXT run to the same frame.
G2DRV handles submission under CORE. LIBSND provides audio.

The 34,440-byte [WLD1 layout](../../system/create/world.h) uses little-endian
words. Four ASCII bytes `WLD1` precede 300 row-major map indices, 16 arrays
of 64 colour indices and four 8,208-byte sprite records. Each record has
two 32-bit words for side and frame count, eight durations in 50 ms units,
and eight 1,024-byte frame slots. Each used frame starts with side² indices.
The atlas has 4,096 hardware tiles. The map art occupies 256 and each
sprite frame takes side²/4. The remaining 280 bytes hold a MUS1 score or
zeros. Run `make -j3 test-create` for the three guest integration tests.
<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
