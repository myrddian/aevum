<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Logo on ÆVUM

The native program `/BIN/LOGO` includes a [Logo interpreter](../lang/logo-v1.md),
an animated turtle, a project gallery, six challenges, ten illustrated
examples with editable code and a manual. Every part of it works from the
keyboard alone. It uses the same
480 × 320 paper full screen and in a window. A step is one pixel.
See the [Logo roadmap](../../archive/plans/2026-12-13-logo-roadmap.md)
for completed milestones and planned features.

Plain `make` installs the same `/BIN/LOGO` in the desktop and shell
images, `build/default.img` and `build/shell.img`. Type **LOGO** in either shell. The program looks for the live
`gui.v1` service, so it also opens a window after you start `GUI` by hand.
If the desktop is out of space, Logo reports the problem and leaves it running.

| How to start | Where it runs | Ctrl+Q |
| --- | --- | --- |
| `LOGO` from the ordinary foreground shell | Full screen | Return to the shell |
| `LOGO` in a desktop shell, the **Logo** desktop object or F10 `logo` | A floating window on DESKTOP or a pane in a tiled frame | Save and close the window |
| `make run-logo` | Full screen on a personal disk | Save and return to My work |
| `make run-logo-gui`, then F10 `logo` | A window on the same personal disk | Save and close the window |

The **Logo** object on the desktop, `LOGO.OBJ` with the turtle icon, opens
Logo while leaving the shell free. Open it again to return to the same
window and drawing. Press F10, type `logo` and press Enter to launch or
focus Logo from the desktop command line, even from another frame. The
frame bar's Logo button has gone: the menu bar's right end is the System
Settings corner.
Typing `logo` directly into a desktop shell also works, with that shell waiting
until you quit. Click a pane or press F11 to change keyboard focus.
The [guide](../../docs/guide/logo.md) is a short introduction for a first start.

The personal full-screen launchers use [kernel session supervision](../abi/kernel-v1.md#session)
with `SESSION=/BIN/LOGO`. The normal system and GUI images retain their own sessions.
The standalone program uses buffered 640 × 480 [LIBGFX](../abi/libgfx-v3.md).
The [LIBGUI](../abi/libgui-v1.md) window needs 480 × 448 visible pixels.
Logo's image always has that size. In a floating window, dragging `[#]` changes
only the window around it: a smaller window cuts Logo off at the right and
bottom, and a larger one shows empty space there. In a tiled frame the desktop adjusts
the split to fit Logo's controls when space permits. Enlarge a clipped pane
by dragging a divider. The desktop owns palette
entries 0–15. When the theme gives pen or panel and paper the same colour
(as in Workstation), Logo draws with Friendly colours in
[shared entries 240–255](../abi/kernel-v6.md#paletteset). Other pixel
programs can also write these entries. Saved pictures still use 0–15.

## Buttons and keys

Logo is the same full screen and in a window, and nothing in it needs a mouse
except a program that reads one. Each screen has a main area, for typing or
choosing, and buttons.

One list for each screen, in [controls.c](../../system/logo/controls.c), holds
its usable buttons. Drawing, mouse clicks and Tab all read that list. It has the
screen's own buttons first, then the bottom bar, then the top bar. A key below
stands on its button.

| State | Bottom bar | Top bar |
| --- | --- | --- |
| Own paper | Run F5, Step F6, Reset Ctrl+R, Speed F8 | File, Book F1, Editor F2, History F4, Inspect F3, My work Ctrl+G, Learn Ctrl+T |
| Example | The same | Back Esc, Book F1, Editor F2, Keep F4, Inspect F3 |
| Learn | The same without Reset | Back Esc, Hint F1, Retry Ctrl+R, Editor F2 (Paper in the editor), and once solved Next or Finish Enter |
| During a run | Pause F5 in place of Run, and Stop Esc | No button can be used, and all stay drawn in one muted colour. In Learn, Ctrl+R still works as Retry: it ends the run and gives clean paper |
| Paused run | Run F5, and Stop Esc | Only Paper F3, or Watch F3 when the panels are hidden |

**Back** and **Next** leave out Esc and Enter while those keys do something else
first. These screens add their own buttons to the bars. A question has no bars.

| Screen | Its own buttons |
| --- | --- |
| File | Save program, Open program, Save picture, New, Quit (Finish when Logo is the session), Back Esc |
| Name of a file | Save or Open Enter |
| History | Keep all A, when it has lines |
| My work | Prev and Next with more than six pictures, New, Copy mine when there are pictures, Back Esc |
| Book shelf | Examples, Manual, Word book, Back Esc |
| Book examples | Prev Left, Next Right, Try it Enter, Edit E, Keep K, Back Esc |
| Word book | Prev Left, Next Right, Back Esc |
| Manual, chapter list | Back Esc |
| Manual, page | Prev Left and Next Right where there is such a page, Try it Enter when it has an example, Back Esc |
| Question | Cancel Esc and two answers |

The hint line above the bottom bar tells which keys the main area takes. While a
program waits for `ASK`, `READWORD`, `READLIST` or `READCHAR`, it tells how to
answer. When a button is outlined it tells what that button does. F9 to F12 are never
hinted, because the desktop uses them.

| Key | In the main area | With a button outlined |
| --- | --- | --- |
| Tab, Shift+Tab | Outline the first or last button | Next or previous button, around the end |
| Arrows | Move the cursor, choice or page | Next or previous button |
| Enter | Draw, open or try, or start a new line in the editor | Press the button |
| Esc | Stop, clear the line or go back one step | Stop a running or paused program. Otherwise remove the outline (in the editor, go to the paper) |
| A letter, Home, End, Page Up, Page Down, Delete | Act on the text | Remove the outline, then act on the text |

- The outline is a red line with a white one inside it. It disappears when its
  button can no longer be used or another screen opens. A mouse click also
  removes it, except in File, the Book shelf and questions.
- File, the Book shelf and questions are made of buttons only. One is always
  outlined there, and Esc leaves the screen.
- In the editor Tab indents by two spaces. Esc outlines the first button and Esc
  again goes to the paper, as **Editor** (F2) does.
- In an example or Learn, Esc first clears a typed line and then goes back.
- Enter and F8 move Speed to the next of its three settings. A click picks the
  third of the slider that it hits.
- F7 also stops a run. Backspace and Delete rub out at the prompt.
- F1 opens the shelf and closes it again, except in Learn, where it is Hint.
  In Learn, F3 works only in a paused run and F4 opens the editor.
- Ctrl+S, Ctrl+O, Ctrl+G and Ctrl+T do nothing in an example or Learn. Ctrl+Q
  goes back there.
- F5 and F6 on a page of the Book or manual with an example run or step that
  example. On any other page they use the child's program.

### Questions

Logo asks before it replaces a file or drops the child's own work or a changed
example. Leaving Learn drops the practice without a question. Ctrl+R clears
the drawing without asking, and Ctrl+Z brings it back until something new is drawn.

**Cancel** is outlined first, so Enter alone changes nothing. Cancel, Esc and N
return to the screen that asked, with its typed name and outlined button as they
were. The function keys and the Ctrl shortcuts do nothing in a question, except
Ctrl+Q, which works as on other screens: it asks if My work cannot be saved or an
example was changed. Otherwise it saves and quits.

| Question | When | Answers |
| --- | --- | --- |
| Replace the existing file? | Save, for a program file other than the open one or for any picture file that exists | Cancel, Save as (S), Replace |
| Save failed. Leave unsaved work behind? | New, Quit or opening a program, when My work cannot save the open picture | Cancel, Save as (S), Discard |
| Keep your changed example? | Esc, Back or Ctrl+Q in an example whose program was edited | Cancel, Keep (K), Discard |

Replace and Discard have no letter. Save as in a picture's question saves a
picture and otherwise the program. Keep appends the example to the child's
program and then goes where Back goes. If the program has no room, Logo says
"No space to keep this." and changes neither the example nor the program. A
changed example is also not replaced by another one: Logo asks to keep it or go
back first.

The desktop's close box cannot ask, because the window is gone when Logo hears of
it. A changed example goes to a [recovery file](#exporting-a-program-or-picture)
instead.

## Book and manual

**Book** (F1) opens a shelf with three choices and Back. **Examples** is outlined
first.

- **Examples** has ten illustrated programs. Trying one puts it on practice
  paper, so the child's own drawing, line and program stay as they are. Back
  returns to them.
- **Manual** opens a list of chapters. Up and Down choose, Enter opens. On a page,
  the arrows turn. Enter tries the page's example, or turns the page when it has
  none. Leaving that example returns to the same page. Esc goes from a page to the
  list, then to the shelf, then to the paper. The chapter that was read last opens
  at the page where it was left, any other chapter at its first page.
- **Word book** has six pages with the number of inputs of each word. A plus
  means that more inputs are possible inside parentheses.

### Manual file

The manual is the text file `/SYS/HELP/LOGOBOOK.TXT`, which `help logobook` also
prints. Logo reads it each time Manual is chosen. It is printable ASCII with LF
line ends, and has at most 32,768 bytes.

| Line | Meaning |
| --- | --- |
| `= ` and a title | Starts a chapter and its first page |
| `-` alone | Starts the next page of the chapter |
| Four spaces and then text | A line of the page's example, without the four spaces |
| Anything else | Text |

A page has at most 16 lines after the one that starts it, with text and example
together, and a line has at most 56 columns with the four spaces. The example is
drawn in a box after the text, and empty lines after its first line are skipped.
A first line with an empty line below it is drawn as a heading. A chapter title of
up to 47 characters stays clear of the page number beside it. Text before the
first chapter is ignored. The list has room for 14 chapters. The pages of any
later one follow those of the fourteenth.

| Problem | What Logo does |
| --- | --- |
| No such file | Says "The manual is not on this disk." and stays on the shelf |
| Empty, too long, unreadable or without a chapter | Says "Cannot read the manual. Check the disk." and stays on the shelf |
| A page with too many lines or a line that is too wide | Shows what fits, leaves out the example and says "This page is too long. Some of it is missing." |

## Learn with the turtle

Choose **Learn** or press Ctrl+T. Start with the turtle facing up. Type
`FD 35` and press Enter. The blue bar shows how far you got and the prompt
suggests the remaining 25 steps. Try `FD 25` to finish the path. Press Enter
again or choose **Next**. Use **Hint** (F1) once for a clue, twice for a working
example and a third time to hide it. **Retry** (Ctrl+R) clears the paper. Up recalls
the last successful command. **Editor** lets you solve a challenge with a
whole program. Press F5 to run it.

The challenges teach distance, turns, pen lifts, squares, repeating a
staircase and using colour. The [checker](../../system/logo/targets.c)
compares the actual visible marks with the target after a successful run.
The dots and turtle are separate overlays. You can use different commands
to make the same picture. Extra strokes, gaps and invisible ink need fixing.
The last challenge asks for green ink 3.

**Back** (Esc) returns to your own paper. Practice code and marks stay separate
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
- The panels move above or below the turtle. Press F3 or choose **Paper**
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
| Book | F1 and Enter for the examples, then Left or Right. Enter tries the example, E edits it, K keeps a copy, Esc or B returns to the shelf |
| Editor | F2 switches between program and paper. Click or drag to select, or use Shift with arrows. Ctrl+A/C/X/V select all, copy, cut and paste. Ctrl+Z/Y undo and redo the last edit |
| Inspect | F3 shows position, heading, pen, ink, mouse and current primitive |
| History | F4, Up or Down and Enter to keep a line. A keeps all remaining lines. A plus marks a kept line |
| Run | F5 runs the editor or a nonempty prompt. During execution F5 pauses and resumes |
| Step | F6 advances through a command or a bounded part of a calculation. The debugger shows the active word and live variables |
| Stop | Escape or F7 interrupts the whole run, including a read or note. Escape again clears the prompt |
| Speed | F8 cycles Walk, Cruise and Instant. The control at the bottom right also accepts clicks |
| Reset | Ctrl+R resets the paper and turtle, keeping definitions and variables. Ctrl+Z on the paper can restore the previous drawing |
| Conversation | Page Up and Page Down scroll recent output |
| File | Ctrl+S saves source, Ctrl+O opens a program. File also offers Save picture, New and Quit or Finish |

Try it enters a separate workspace. **Back** (Esc) returns to your drawing or to
the manual. **Keep** appends the example to your program for further editing.
Check for duplicate procedure names when combining examples.

## Keeping your work

The two Logo launch targets above use [a personal disk](../../tools/logo-session.sh),
`$HOME/.aevum/logo/v2.img`. `run-logo-v2` and `run-logo-gui-v2` are other names for them.
The first launch copies the system image once. Subsequent launches
reuse that image, including its installed programs. An older `v1.img` in the
same folder is no longer opened, and each start says so and leaves it as it is. Switching modes changes
`/SYS/BOOT.CFG` on a staged copy. Only one launcher can use a disk at once.
Back up the image while the simulator is closed. Use a separate directory
for another child or a fresh install. For example, these commands share
one workspace.

```sh
LOGO_HOME="$HOME/.aevum/ada" make run-logo
LOGO_HOME="$HOME/.aevum/ada" make run-logo-gui
```

The ordinary `make run-gui` target uses a temporary
disk. A green light there means saved for this simulator session only.

### My work

Logo saves after about 1.2 seconds of idle guest time and before switching
projects, entering practice or quitting. The square beside **My work** is
yellow while a save is pending, green once written, red on failure and grey
on a fresh page. Stop a running program and wait for green before closing
the simulator normally. Forced termination can lose work.

Press Ctrl+G or choose **My work** to see six previews per page, most recent
first. F9 also works full screen. The desktop uses F9 to switch
frames. Use the arrows and Enter or click a picture. **New** starts a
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
  source, recent commands (.TXT) and the picture. A changed example that is open
  when its window is closed goes to such files too, as `RECOVER1.LGO` and so on.
  Open the recovered source by name. Forced termination, a full disk or losing a volatile disk can lose work.

The first note attempts to acquire [LIBSND](../abi/libsnd-v1.md). When sound
is busy, the program continues with silent timed notes. The claim lasts until
the Logo task exits. Program input uses ordinary character events. The desktop's
eight-event mailbox can drop long input bursts. Prefer editor paste for a large
program in a window.

## Verification

Run `make test-logo`. The [guide](../../docs/guide/logo.md#tests) lists its
targets. The [language tests](../../tests/logo/language.c)
exercise the same sources as the guest. The [guest test](../../tests/integration/gui/logo.py)
boots Logo, drives input, reads the raster, measures audio, exports a disk
and reopens a saved procedure under the desktop. The [workspace test](../../tests/integration/gui/logo_workspace.py)
switches a private test disk between standalone and GUI sessions, checks
challenge progress, restores a draft and simulates a damaged file. The
[debugger test](../../tests/integration/gui/logo_debug.py) checks the installed
binary and reads the highlighted source and changing values from the display
after launching from the shell and a manually started GUI. It also minimises
and restores a drawing in the default floating desktop. The book illustrations are
[generated](../../tools/logo-book.c) by executing the bundled lessons at build
time. The guest executes editable Logo when the lesson runs.

The [button test](../../tests/logo/controls.c) checks the button list and hint of
each state on the host. The [manual test](../../tests/logo/manual.c) checks that
every page fits, runs every example and every line that chapter 13 offers, and
finds each word of the language there once. The
[journey](../../tests/integration/gui/logo_journey.py) uses Logo from its start to
its end with keys only, following the screen and the manual, from the shell
without the GUI and on the desktop.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
