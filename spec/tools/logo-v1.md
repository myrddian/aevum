<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Logo on CONS-32

The native program `/BIN/LOGO` includes a [Logo interpreter](../lang/logo-v1.md),
an animated turtle, a project gallery, six challenges and ten illustrated
examples with editable code. It uses the same
480 × 320 paper on both graphics devices. A step is one pixel.
See the [Logo roadmap](../../docs/superpowers/plans/2026-12-13-logo-roadmap.md)
for completed milestones and planned features.

Plain `make` installs the same `/BIN/LOGO` in the V2 desktop and shell
images, `build/default.img` and `build/shell.img`. The legacy V1 images also
include it. Type **LOGO** in either shell. The program looks for the live
`gui.v1` service, so it also opens a window after you start `GUI` by hand.
If the desktop is out of space, Logo reports the problem and leaves it running.

| How to start | Where it runs | Ctrl+Q |
| --- | --- | --- |
| `LOGO` from the ordinary foreground shell | Full screen | Return to the shell |
| `LOGO` in a desktop shell, the **Logo** desktop object or F10 `logo` | A floating window on DESKTOP or a pane in a tiled frame | Save and close the window |
| `make run-logo` or `make run-logo-v2` | Full screen on a personal disk | Save and return to My work |
| `make run-logo-gui` or `make run-logo-gui-v2`, then F10 `logo` | A window on the same personal disk | Save and close the window |

The **Logo** object on the desktop, `LOGO.OBJ` with the turtle icon, opens
Logo while leaving the shell free. Open it again to return to the same
window and drawing. Press F10, type `logo` and press Enter to launch or
focus Logo from the desktop command line, even from another frame. The
frame bar's Logo button has gone: the menu bar's right end is the System
Settings corner.
Typing `logo` directly into a desktop shell also works, with that shell waiting
until you quit. Click a pane or press F11 to change keyboard focus.

The personal full-screen launchers use [kernel session supervision](../abi/kernel-v1.md#session)
with `SESSION=/BIN/LOGO`. The normal system and GUI images retain their own sessions.
The standalone program uses buffered 640 × 480 [LIBGFX](../abi/libgfx-v3.md).
The [LIBGUI](../abi/libgui-v1.md) window needs 480 × 448 visible pixels.
Drag `[#]` to resize a floating window. In a tiled frame the desktop adjusts
the split to fit Logo's controls when space permits. Enlarge a clipped pane
by dragging a divider. The desktop owns palette
entries 0–15. When the theme gives pen or panel and paper the same colour
(as in Workstation), Logo draws with Friendly colours in
[shared entries 240–255](../abi/kernel-v6.md#paletteset). Other pixel
programs can also write these entries. Saved pictures still use 0–15.

## Learn with the turtle

Click **Learn** or press Ctrl+T. Start with the turtle facing up. Type
`FD 35` and press Enter. The blue bar shows how far you got and the prompt
suggests the remaining 25 steps. Try `FD 25` to finish the path. Press Enter
again or click **Next**. Use **Hint** once for a clue, twice for a working
example and a third time to hide it. **Retry** clears the paper. Up recalls
the last successful command. **Editor** lets you solve a challenge with a
whole program. Press F5 to run it.

The challenges teach distance, turns, pen lifts, squares, repeating a
staircase and using colour. The [checker](../../system/logo/targets.c)
compares the actual visible marks with the target after a successful run.
The dots and turtle are separate overlays. You can use different commands
to make the same picture. Extra strokes, gaps and invisible ink need fixing.
The last challenge asks for green ink 3.

**Back** returns to your own paper. Practice code and marks stay separate
and disappear when you leave. Logo records completed challenges in
`/WORK/LOGO/LEARN.DAT`. Next time it starts at the first unfinished
challenge. Finishing all six lets you play again from the beginning.

## Step through a program

Press **Step** (F6) on the paper with an empty prompt and editor. Logo
borrows a fresh page for the book's **Growing spiral**. The first step
sets `SIDE` to 20. Keep pressing Step to choose an ink colour, move the
turtle, turn and add 4. When you see `Global SIDE  20 -> 24`, how far
will the turtle go next? Press **Stop**, then **Back** to return to your
own page. **Keep** copies the example into your editor after stopping.

Try your own code at the prompt or in the editor. F6 starts it and pauses
after one command, including its movement. F5 pauses a running program or
continues from that exact point. Escape or F7 stops it and keeps the marks.

- The blue line and yellow word show the instruction just executed. Words
  on the same line light up separately. For generated instructions or an
  older version of the editor, the command name still appears.
- The top bar shows the current procedure, its call depth and the innermost
  repeat counter. A long calculation or empty loop pauses periodically.
- A yellow row marks the latest assignment in the step. **G** means a global
  name. **L** means a procedure input or local name, which disappears when
  that call returns. Click a row or use Up and Down for a longer preview.
  Left and Right or Page Up and Page Down move between groups of six.
- The panels move above or below the turtle. Press F3 or click **Paper**
  for the full drawing and printed output. Press F3 again for **Watch**.

## Drawing your first picture

At the question mark type `FD 100` and press Enter. Try `RT 90`, then `FD 50`.
Press Up to recall a line, use Left or Right to edit it and press Enter again.
Try entering the next program one line at a time. Logo waits for END.

```logo
TO SQUARE :SIDE
  REPEAT 4 [FD :SIDE RT 90]
END
CS
REPEAT 12 [SQUARE 60 RT 30]
```

TO puts the definition into the editor. The two following commands draw the
picture immediately. Press F4, then A to add those commands to the editor too.
Ctrl+S saves the resulting program. After opening it again, press F5 to draw.

| Action | Controls |
| --- | --- |
| Book | F1, then Left or Right. Enter tries the example, E edits it, K keeps a copy, B returns |
| Editor | F2 switches between program and paper. Click or drag to select, or use Shift with arrows. Ctrl+A/C/X/V select all, copy, cut and paste. Ctrl+Z/Y undo and redo the last edit |
| Inspect | F3 shows position, heading, pen, ink, mouse and current primitive |
| History | F4, Up or Down and Enter to keep a line. A keeps all remaining lines. A plus marks a kept line |
| Run | F5 runs the editor or a nonempty prompt. During execution F5 pauses and resumes |
| Step | F6 advances through a command or a bounded part of a calculation. The debugger shows the active word and live variables |
| Stop | Escape or F7 interrupts the whole run, including a read or note. Escape again clears the prompt or leaves a panel |
| Speed | F8 cycles Walk, Cruise and Instant. The control at the bottom right also accepts clicks |
| Reset | Ctrl+R resets the paper and turtle, keeping definitions and variables. Ctrl+Z on the paper can restore the previous drawing |
| Conversation | Page Up and Page Down scroll recent output |
| File | Ctrl+S saves source, Ctrl+O opens a program. File also offers Save picture, New and Quit or Finish |

Try it enters a separate workspace. Click **Back** in the top left to return to
your drawing. **Keep** appends the example to your program for further editing.
Check for duplicate procedure names when combining examples. The book ends with
six reference pages giving ordinary input counts. A plus indicates more inputs
are possible inside parentheses.

## Keeping your work

The four Logo launch targets above use [a personal disk](../../tools/logo-session.sh).
V2 uses `$HOME/.cons32/logo/v2.img` and V1 uses `$HOME/.cons32/logo/v1.img`.
The first launch copies the matching system image once. Subsequent launches
reuse that image, including its installed programs. Switching modes changes
`/SYS/BOOT.CFG` on a staged copy. Only one launcher can use a disk at once.
Back up the image while the simulator is closed. Use a separate directory
for another child or a fresh install. For example, these commands share
one V2 workspace.

```sh
LOGO_HOME="$HOME/.cons32/ada" make run-logo-v2
LOGO_HOME="$HOME/.cons32/ada" make run-logo-gui-v2
```

The ordinary `make run-gui` and `make run-gui-v2` targets use temporary
disks. A green light there means saved for this simulator session only.

### My work

Logo saves after about 1.2 seconds of idle guest time and before switching
projects, entering practice or quitting. The square beside **My work** is
yellow while a save is pending, green once written, red on failure and grey
on a fresh page. Stop a running program and wait for green before closing
the simulator normally. Forced termination can lose work.

Press Ctrl+G or click **My work** to see six previews per page, most recent
first. F9 also works full screen and on V1. The V2 desktop uses F9 to switch
frames. Click a picture or use the arrows and Enter. **New** starts a
different project. **Copy mine** or Ctrl+Shift+S creates a separate copy
of the current project. Reset clears the current drawing and autosaves the
result. Use Ctrl+Z straight away to undo a reset.

Each numbered `.LWS` file in `/WORK/LOGO/DESK` stores a thumbnail, turtle,
paper, pen marks, editor text and position, prompt draft, history, speed and
global data. Logo reloads the newest readable project and checks its
procedure definitions without running the program. Incomplete source stays
editable. Active instructions, undo, sound and output scrollback are transient.
The [snapshot format](../../system/logo/snapshot.c) allows 32 KiB of encoded
globals up to 63 levels deep. If they exceed that budget the drawing and
code still save with a warning. The gallery has 999 slots, subject to disk
space. A stamp conflict leaves the disk version alone. Use Ctrl+Shift+S to
keep the new version separately.

### Exporting a program or picture

The first save creates `/WORK/LOGO`. A name stem has 1–36 printable characters
without a slash. Use Backspace to edit the suggested name. Open lists the first
ten programs and accepts a typed name for any other program.

- `.LGO` is editable ASCII source up to 32 KiB. Loading normalises CRLF to LF
  and opens the editor. Running checks procedure structure before installing
  definitions. Insert any desired initialisation into the program itself.
  This export excludes variables, the running stack and unkept prompt history.
- `.PIC` is a picture export of exactly 153,600 bytes, 480 indices per row
  from the top left. Each byte is in 0–15. The turtle, controls, cursor and
  debugger and inspector are excluded. Use the drawing palette to display the export.
- Save checks the file stamp before replacing an opened program. A changed
  stamp requires a different name. Allow room for a full replacement chain.
  The check and write are separate disk operations.
- Closing the pane externally can bypass the save dialogue. If the last
  checkpoint fails, Logo tries to write numbered `RECOVER` files containing
  source, recent commands (.TXT) and the picture. Open the recovered source by
  name. Forced termination, a full disk or losing a volatile disk can lose work.

The first note attempts to acquire [LIBSND](../abi/libsnd-v1.md). When sound
is busy, the program continues with silent timed notes. The claim lasts until
the Logo task exits. Program input uses ordinary character events. The desktop's
eight-event mailbox can drop long input bursts. Prefer editor paste for a large
program in a window.

## Verification

Run `make test-logo`. The [language tests](../../tests/logo/language.c)
exercise the same sources as the guest. The [guest test](../../tests/integration/gui/logo.py)
boots V1 and V2, drives input, reads the raster, measures audio, exports a disk
and reopens a saved procedure under the desktop. The [workspace test](../../tests/integration/gui/logo_workspace.py)
switches a private test disk between standalone and GUI sessions, checks
challenge progress, restores a draft and simulates a damaged file. The
[debugger test](../../tests/integration/gui/logo_debug.py) checks the installed
binary and reads the highlighted source and changing values from the display
after launching from the shell and a manually started GUI. It also minimises
and restores a drawing in the default V2 floating desktop. The book illustrations are
[generated](../../tools/logo-book.c) by executing the bundled lessons at build
time. The guest executes editable Logo when the lesson runs.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
