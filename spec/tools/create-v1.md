<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CREATE game studio for Graphics V2

Run `make run-gui`. Click CREATE for the default C project or enter
`create QUEST lisp` in the floating shell. CREATE opens a window on the
desktop for the project, with its source in the code view. Press F5 to
play. Move with the arrow keys or WASD. Pick up a gem to hear the synth.
Press Q to return to the studio. In the C starter, click just before the
`1` in `static int x = 1, y = 1;` on line 10, type `2` and press Delete; in
Lisp, change `(defparameter *x* 1)` on line 7 to `(defparameter *x* 2)` the
same way. Press F5 again and take one step right. Your character now starts
next to the first gem.

The launch target uses a volatile image. For a persistent disk, build
`build/gui-v2.img`, `build/cons32-desktop` and `build/kernel.c32n`. Copy
the image once to a new file and use that file for subsequent launches.

```sh
cp -n build/gui-v2.img games.img
build/cons32-desktop --graphics v2 --disk games.img build/kernel.c32n
```

## Projects

| Launch | Source | Play outside the editor after F5 |
| --- | --- | --- |
| The desktop's CREATE icon, or `create` in a shell on the desktop | `/WORK/GEMRUN/GAME.C` | `/WORK/GEMRUN/PLAY` |
| `create ROBOT hc` in a shell on the desktop | `/WORK/ROBOT/GAME.HC` | `/WORK/ROBOT/PLAY` |
| `create QUEST lisp` in a shell on the desktop | `/WORK/QUEST/GAME.LSP` | `/SYS/LIB/LISPCART /WORK/QUEST` |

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

## Studio

CREATE runs on the desktop only. Its window, titled with the project's
name, opens at 1,024 × 688, the whole desktop between the menu bar and the
taskbar. The sizing control and zoom resize it down to 640 × 400, and the
layout follows. The desktop's menu bar shows CREATE's menus while the
window has the focus. CREATE draws with LIBKIT, the desktop's toolkit. Its chrome uses only
the theme's 16 toolkit roles, which `make test-gui-v2-frame` checks in FRIENDLY and WORK; the
toolbar icons keep their workstation colours, and the code, map and art keep their own.

From the top, the window holds the icon toolbar, the project tree beside
the documents, the Output pane under the documents and the status line.
The tree shows the project, its source file under Source, and the parts of
`WORLD.DAT` under World: Map, Sprites 0 to 3, Tiles and Music. Open a part
with a double click, or select it and press Enter. Documents are tabs;
opening one already open selects its tab, and its close box closes it.
Split moves the selected document into a second tab area beside the
first, and Split again brings it back. The Output pane's Build tab lists
the last build's compiler, linker or Lisp diagnostics, ending with
`Build failed` after a failure, and comes back into view when a build
fails. A diagnostic of the form `FILE:LINE:` or `FILE(LINE)` that names
the project's source takes Enter or a double click to the code with the
caret on that line; other rows do nothing, whether they name another file
(an included header, say), a linker line or a Lisp error. A Lisp error
reads `GAME.LSP stage: message` and carries no line. F5 and Run build
first and play only if the build succeeds; a failure leaves the display
with the studio and shows the Output pane. The status line describes the toolbar button
under the pointer, or the last result, and while the code is the active
document it reports the caret as `Ln L, Col C`.

The code document is the source with line numbers and a vertical scroll
bar. Syntax colours recognise comments, literals, keywords and function
calls in the theme's colours. In a two-colour theme such as WORK, where
those colours cannot differ from the text's, keywords and comments show
inverted and the rest plain. After a failed build the line of the first
error that names the source is filled in the theme's error colour until
the next build or edit. Enter or a double click on a diagnostic in the
Build tab that names the source as `FILE:LINE:` shows the code with the
caret on that line.

The Map document shows the 20 × 15 map over a palette of its 16 tiles,
each swatch labelled with its hex digit. The map scales to 8, 16 or 24
pixels a cell, whichever fits, and the palette wraps into rows when the
document is narrow, as in a split beside the code. Click a cell to paint it
with the selected tile, or drag to paint a line of cells. The right button
erases to tile 0 the same way. Click a swatch or type `0`–`9` or `A`–`F`
to select a tile, and type `Z` or use Undo to undo the last stroke. The map
keeps 16 strokes of undo.

Sprites 0 to 3, Tiles and Music each have an Import... button that opens
the file dialog on `/WORK`; Music also has Clear, which removes the score.
A Sprites document describes its bank, such as `8 x 8, 2 frames`, and
shows each frame 64 pixels square. Tiles shows the 16 tiles and names the
selected one, `Imports start at tile F` for instance: click a tile to
select it. The map's palette selects the same tile. Music shows
`Score: 120 BPM, 1 bar` or `No score`.

| Map view | How to use it |
| --- | --- |
| Pointer | Click or drag to paint cells; the right button erases to tile 0. Click a swatch to select its tile. |
| Keys | `0`–`9` and `A`–`F` select a tile, and `Z` undoes the last stroke. |

| Code view | How to use it |
| --- | --- |
| Pointer | Click to place the caret. The scroll bar and the wheel scroll the lines. The code, or the document last shown, has the keys at launch, after a View change and after a toolbar button, without a click. |
| Keys | Arrows, Home, End and Page Up/Down move the caret. Backspace and Delete erase, Enter keeps the line's indent and Tab types four spaces. |
| Edit | Ctrl+C and Ctrl+X act on the line, Ctrl+A selects the whole buffer, Ctrl+V pastes clipboard text and Ctrl+Z undoes. Typing replaces a selected buffer. |

| Menu | Items |
| --- | --- |
| File | New Project, Open Project, Save (Ctrl+S), Save All, Close Tab, Quit CREATE (Ctrl+Q) |
| Edit | Undo (Ctrl+Z), Cut (Ctrl+X), Copy (Ctrl+C), Paste (Ctrl+V), Select All (Ctrl+A), Find (not yet available) |
| View | Split, Project Tree, Output, each checked while shown |
| Project | Import Sprite, Import Tiles, Import Music, Clear Music |
| Build | Build, Run (F5) |
| Help | CREATE Guide |

The toolbar holds New Project, Open Project and Save; Cut, Copy, Paste,
Undo and Find; Build and Run; and Split, with a tooltip on each.

The desktop shows the global menu bar only on DESKTOP in a workstation
theme such as FRIENDLY. Under WORK there is no bar, so the View toggles (Split,
Project Tree, Output) and the CREATE Guide are not available there; the
toolbar still splits, and Ctrl+Q quits through the same save prompt as
Quit CREATE, as it does in every theme.

- **New Project** takes a name and optionally `c`, `hc` or `lisp`, as the
  `create` command does, and opens that project in a new window. An
  existing name opens that project. A name must be 1 to 24 letters,
  digits, `-` and `_`.
- **Open Project** opens a file dialog on `/WORK`. Choose the project's
  folder, or any file in it. The folder must hold a source and
  `WORLD.DAT`.
- Both check the choice before they ask about pending edits: a name or
  language that `create` would refuse, or a folder that is not a project,
  leaves the studio and its edits as they were and says why in the status
  line. If a project that passed the checks still cannot be loaded and the
  one being left cannot be reopened either, CREATE ends with a message on
  the console it was started from. `create` with an unknown language makes
  no folder.
- **Edit** commands act on the active document, the tab last chosen or
  the document last clicked in: Undo, Cut, Copy, Paste and Select All on
  the code, Undo on the map. Code has 12 undo steps, the map has 16. Cut
  and Copy take the current line, or all the code after Select All.
- **Import** opens a file dialog on `/WORK`, from the Project menu or from
  the Import... button of a Sprites, Tiles or Music document. A sprite
  replaces the bank of the Sprites document last shown, bank 0 at first.
  Tiles replace the map palette from the selected tile on, tile 1 at
  first; select another in the Tiles document or the map's palette.
  Imports take effect at once, and Save or a build embeds them.
- **Build** saves, then compiles and links a C or HolyC32 game into PLAY.
  A Lisp game is compiled when it runs. **Run** builds and lends the
  display to the game. Q or Escape returns to the studio.
- **Quit CREATE**, the window's close box, New Project and Open Project
  ask first when edits are pending: Save, Discard or Cancel. Escape does
  not close CREATE.

The source limit is 8,192 ASCII bytes including tabs and LF.
Original art files stay independent of the project.

## Make your own art and music

- Save a character with [PIXEL](pixel-v1.md). In CREATE choose
  Project > Import Sprite and `/WORK/PIXEL.SPR` to replace the hero.
  Each of four banks takes an 8, 16 or 32 pixel square with up to eight
  frames. Visible layers flatten in order. Colour zero is transparent.
- Draw an 8×8 animation in PIXEL and import the SPR with Project >
  Import Tiles. Each frame fills one consecutive swatch, from the
  selected tile on. A packed
  `.TIL` export also works, starting with its first 32-byte tile. The
  entire import must fit through tile F.
- Save a loop with [MUSIC](music-v1.md) and import `/WORK/TUNE.MUS`
  with Project > Import Music. Voices 0–3 play the imported score and voice 4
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

The studio uses LIBKIT over LIBGUI. Guest CC and LD build the C and HolyC32 games.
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
zeros. Run `make -j3 test-create` for the guest integration tests: the
studio's frame, resizing, quit prompt and code view, the desktop icon,
typing at six characters a second, Ctrl across a change of focus, the close
box, Ctrl+Q under WORK and the project checks, and
a game edited in the code view, its map painted in a split beside the code,
built and played in each language, all on the V2 desktop. The C game also
imports through the Sprites, Tiles and Music documents.
<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
