<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Desktop bottom rows: menu items first, then a Run box

## Why

The owner (2026-12-19/20) finds the three text rows at the bottom of the desktop distracting and
old-style: the command line (row 45), the mouse-documentation line (row 46) and the who line
(row 47, "USER FRIENDLY TASK - 60 FPS ...K FREE"). They should go. The command line is the
desktop's launcher, though, as in a tiling window manager, and some of its commands have no other
way in. The owner's condition: no command may lose its only way in. So the gaps get menu items
first, then the rows go and F10 opens a Run box that keeps every command.

## Goals

- Stage 1, menu gaps (the Desktop menu, `system/gui/menu_tree.HC`, `menu_input.HC`):
  - **New Frame**: makes the next free frame named `FRAME2`, `FRAME3`, ... and shows it, as
    `frame NAME` does. (Owner's call pending a name prompt; the Run box's `frame NAME` still names
    frames freely.)
  - **Close Pane**: does what the `close` command does to the focused pane or window. Disabled or
    absent when nothing is focused.
  - **Held programs**: while programs are held, the Desktop menu lists `Resume NAME` for each one,
    as `resume ID` does, and `End NAME`, which ends it as the hold question's `e` does.
- Stage 2, the rows go:
  - Rows 45 to 47 are removed in every theme; panes and the V2 desktop area take the screen down to
    the bottom (GUI_PANE_ROWS and every row constant and geometry that assumes them). *Superseded
    by the revision below: this applies to the V2 display only, in every theme there.*
  - **Run box**: F10, and a new Desktop menu item **Run...**, open a one-line box centred on the
    screen, drawn in the menus' style (the drop-down look of the theme in use, pixel or cell). It
    keeps the command line's behaviour: built-ins, saved commands, programs, Tab completion
    (complete.HC), Up/Down history (history.HC). Return runs the line and closes the box; Escape
    closes it. The input is GUI2's own, so the desktop's rule that no client supplies a launch
    path or command line still holds.
  - **Messages**: everything CmdlineMessage shows today (not found, held lists, "Close a window
    first", theme errors, folder and object messages, about 57 call sites) shows in the menu bar,
    right-aligned before the system corner, until the next message or about 5 s. While the Run box
    is open its message shows in the box instead.
  - **The hold question** (End or Keep, asked on the command line after Ctrl+Alt+F12) goes: a hold
    keeps the program, says so as a message, and the Desktop menu's Resume and End items act on it.
  - The mouse-documentation line and the who line are removed with no replacement. FPS and free
    disk move to the About/VERSION dialog in the next piece of work, not here.

## Revision after Stage 1 (2026-12-20)

Stage 1 found that the menu bar exists only on the V2 (compact) display, and that display has no
hold or resume (kernel v14), so the Resume/End items cannot appear there today. The obsolete V1
and emulator_2 displays have no menu bar, and the hold question is their only way to end a held
program. So Stage 2 applies to the V2 display only, the only CONS-32 graphics hardware: there the
rows go and the Run box and menu-bar messages replace them. The V1 and emulator_2 paths keep their
rows, command line and hold question unchanged. The "hold question goes" goal above is dropped.
The Desktop menu's Resume and End items were dropped as dead code: no display both holds and has a
menu bar.

## Revision: taskbar restored (2026-12-20)

After Stage 2 shipped, the owner missed the taskbar and chose to bring it back as one row at the
foot of the screen, on the V2 DESKTOP only, in every theme. It is the old row-46 taskbar
(desktop.HC `DeskTasks`, workstation.HC's button art), drawn on row 47: the MAIN and DESKTOP
switch, then a button per window in slot order that focuses, restores or minimises it, with
FRIENDLY's mint and amber lights. Everything else from Stage 2 stays: no command line or who line,
the Run box, bar messages and the System corner's window list, in every theme.

- MAIN and the other tiled frames keep the full height, 47 rows, to the foot of the screen; only
  DESKTOP gives up the last row. The row's chrome follows the shown frame (chrome.HC `TaskRow`,
  `ShownRows`), so switching frames brings the taskbar back or gives the row to the panes.
- Desktop windows stop above it: `DESK_BOTTOM` is 752 on V2, so zoom, drags, sizing, Arrange
  Windows, new-window placement, shadows and the wallpaper stop there, as they stopped above the
  command line before Stage 2. A zoomed window is 1024 × 736 with its title, a body of 1024 × 720.
- `GUI_KIT_H_MAX` stays 736: a TERM tile in a full-height tiled frame is told a body of up to
  1024 × 736, so lowering it would refuse those resizes. A DESKTOP window opened with images taller
  than 720 opens at a 720 body and is told so at once by a resize event, as a TERM tile is told its
  body; until this fix (review, fix round 1) it was clipped and never told, a gap that #109 opened
  on `emulator_2` too when it raised the limit from 688. A least body over 720 cannot be met: the
  sizing control stops at the tallest window (`SurfaceLeastH`), and that window is clipped.
- Tests: `menus.py` checks the switch and the probe's button on row 47 in FRIENDLY and WORK, the
  mint and amber lights, a restore from the button, MAIN without the taskbar and a zoom that stops
  above it; `shadows.py`, `compact.py` and `compact_bench.py` press the taskbar again.

## Non-goals

- The VERSION dialog, the Object Inspector on the toolkit and the file explorer (next pieces).
- A LIBKIT client for the Run box: a client that can send command lines to the desktop would break
  the desktop protocol's rule that no caller supplies a launch path.
- Submenus: held items are listed flat in the Desktop menu, as frames are.

## Approaches considered

1. Delete the rows and the command line outright: rejected, it strands `frame`, `held`/`resume`,
   saved commands, `pixels` and `scene`.
2. A LIBKIT Run app talking to the desktop over IPC: rejected, see Non-goals.
3. **Chosen**: menu items for the common gaps, then a GUI2-drawn Run box that keeps every command.

## Constraints

docs/coding-standard.md limits (files warn 400 / fail 450 lines, routines 100, lines 120 columns).
Update spec text and tests that describe the rows, the command line or the hold question
(tests/integration/gui/cmdline.sh, layout.sh, fullscreen.sh, menus.py, events.sh, pixels.sh, ...).
Run `make test` and `make test-desktop`; never `make test-selfhost`.

## Follow-ups

- V2 measures neither the frame rate nor free disk now that the who line is gone (gui.HC
  StatusTick); they return with the About/VERSION dialog.
- The first keystroke after a window move is 50 ms on V2, 33 before: CompactCatchUp's idle compose
  stands in for the who line's redraws. A present-only compose had an upload refused, not
  root-caused (archive/research/perf-log.md, "Desktop bottom rows").
- Closing the Run box over a tiled frame redraws the whole frame; a repair of its rows would do.

## Left to the builder

The Run box's exact size and position, how the message strip truncates, and how each existing
test is rewritten to drive the Run box instead of row 45.
