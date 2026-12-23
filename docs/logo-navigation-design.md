<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Logo navigation and manual: design

Status: approved by the owner on 23 December 2026 and built. [What changed](#what-changed-while-building) lists the differences, and the [Logo workspace specification](../spec/tools/logo-v1.md#buttons-and-keys) describes the result. Items marked *Claude's call* were not discussed with the owner.

## Intent

Logo should be a kid-friendly experience with a low barrier to entry. Today many keys are hidden, and a child has no way to discover them. After this change, every screen shows what to press, and a longer manual shows what Logo can do.

## Constraints

- Logo runs without the GUI, full screen from the command line, and also in a desktop window. Navigation, hints and the manual are identical in both. Nothing here may need the desktop, LIBGUI or a mouse.
- LIBKIT needs the desktop, so Logo keeps its own drawing code.
- The desktop keeps F9 to F12, so Logo shows no hint for them.
- The drawing stays 480 × 320 at its present position. Saved work keeps its format.

## Approaches

| Approach | Trade-off |
| --- | --- |
| 1. Show the shortcuts on the buttons | Smallest change, but some buttons still need a mouse |
| 2. The same few keys on every screen, with a hint line | Everything is reachable, with more input code to change |
| 3. A large start menu | Friendly first minute, but an extra step at every launch |

The owner chose 1 and 2 together, plus a more detailed manual. The start menu is not part of this work.

## Navigation

Each screen has a main area, for typing or picking, and buttons.

| Key | In the main area | On the buttons |
| --- | --- | --- |
| Tab, Shift+Tab | Go to the buttons | Next or previous button |
| Arrows | Move the cursor, choice or page, as now | Next or previous button |
| Enter | Draw, open or try, as now | Press the outlined button |
| Esc | Stop, clear the line or go back one step | Return to the main area |

- Tab reaches every button on the screen, including those in My work, Book, History, File and the questions. Buttons that cannot be used at that moment are skipped.
- In the program editor Tab still indents. Esc goes to the buttons, and Esc again returns to the paper.
- A question that could lose work starts with **Cancel** outlined. Enter alone never replaces a file or discards work.
- Existing shortcuts stay, with one exception: F3 no longer acts as **Next** in Learn.
- In Learn and in a book example, Esc clears a half-typed command before it leaves.
- The prompt gains the forward Delete key. *Claude's call.*

## What the screen shows

```text
 File   Book   Editor  History  Inspect  My work  [Learn ]
        F1     F2      F4       F3       Ctrl+G   [Ctrl+T]

                        (drawing)

 Hello! Try FD 100 and press Enter.
 Step grows a spiral. Learn gives you a challenge.
 ? FD 100_
 Enter: draw it   Up: last line   Tab: buttons
 [ Run ] [Step ] [Stop ] [Reset ]    Walk --#-- Instant
 [ F5  ] [ F6  ] [ Esc ] [Ctrl+R]            F8
```

- Buttons in the top and bottom bars show their name with the shortcut below it.
- The hint line always describes the current screen. When a button is outlined, it says what that button does, for example `Run draws your program.   Enter: press   Esc: back`.
- While a program runs, the hint line shows how to pause and stop it.
- Tighter line spacing makes room for the hint, so both lines of recent output stay.
- Messages that say "click" are reworded so that they also make sense without a mouse.

## Manual

One text file, `system/help/LOGOBOOK.TXT`, is the only copy. Its lines are at most 56 characters so that it fits inside Logo. It can be read in two places:

- **In Logo:** Book opens on three choices, **Examples**, **Manual** and **Word book**, with Examples outlined. Reaching an example therefore takes one more Enter than before. The manual shows a chapter list and pages turned with the arrows. On a page with an example, Enter tries it on practice paper.
- **At the command line:** `help logobook`. The short `help logo` page points to it.

Chapters:

1. Finding your way around
2. Moving the turtle
3. Pens, colours and paper
4. Repeating
5. Teaching Logo a new word
6. Numbers and sums
7. Words and lists
8. Making choices
9. Asking questions and using the mouse
10. Music
11. Saving, opening and My work
12. When something goes wrong, including Step
13. Every word, with one line on what it does
14. For grown-ups: disks, files and limits

A new page, `docs/guide/logo.md`, introduces Logo to readers of the repository and links to the manual instead of repeating it.

## What changed while building

- File, the Book choices and the questions are made of buttons only, so one is always outlined there and Esc leaves the screen.
- **Stop** shows only while a program runs or is paused, because at other times there is nothing to stop.
- During a run Esc always stops the program, even with a button outlined. Otherwise Esc leaves the buttons first.
- While a program waits for an answer, the hint line shows how to give it.
- In a question the function keys and Ctrl shortcuts do nothing, except Ctrl+Q. It asks if My work cannot be saved or an example was changed, and otherwise saves and quits.
- The top bar stays drawn in a muted colour during a run instead of disappearing. Learn has no **Reset**, because **Retry** does the same and more.
- In the word book, F5 and F6 run the child's own program. On a page with an example they run that example.
- The Book choices have a fourth button, **Back**, for mouse users.
- A third question protects a changed example: Esc, **Back** and Ctrl+Q ask **Cancel**, **Keep** or **Discard**. **Keep** then goes where **Back** goes. The desktop's close box cannot ask, so Logo saves the change in a recovery file.
- Leaving an example of the manual returns to its page. A chapter that is opened again goes on at the page read last.
- `SAVE` and `LOAD` are plain text in the manual, because they do not work on practice paper.
- A page of the manual that is too long shows what fits, without its example.
- `help` printed less than 4 KiB of a page. It now prints all of it, which `help logobook` needs.

## Not included

- The large start menu
- Copy, paste and word jumps at the prompt
- Changes to the Logo language, the challenges or the ten examples

## Left to the builder

- How the button lists are stored. Drawing, mouse clicks and Tab should share one list per screen, so that a button cannot be reachable by one and missed by another.
- File splits needed to stay within the size limits.
- The exact wording of hints and manual pages, in short sentences for a child who has just started reading.

## Checks

- A guest test completes these tasks using only the keyboard, both full screen without the GUI and in a desktop window: start a new picture, solve a challenge, try an example, read a manual page, save a program and quit.
- A test walks Tab through every screen and checks that each usable button is reached.
- A test checks that Enter alone in either question changes nothing on disk and discards nothing.
- A host test runs every example in the manual and checks that chapter 13 covers every word in `system/logo/words.c`.
- `make test`, `make test-logo` and `make test-desktop` pass, and screenshots of each screen are reviewed for crowding.
- `spec/tools/logo-v1.md`, `system/help/LOGO.TXT`, `docs/software/programs.md` and the guides match the result.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
