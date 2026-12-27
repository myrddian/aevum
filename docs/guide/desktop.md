<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Using the desktop and shell

How to work in the V2 desktop, its applications and the shell. [Programs](../software/programs.md) explains how they are built.

## The desktop

**V2 desktop.** Run `make run-gui` for the native 1024 × 768 GUI.
It opens DESKTOP with a floating shell. Click the icons down the left
to open a shell, list files in `/BIN`, start PIXEL, MUSIC or CREATE, or
open a native Lisp Listener.
Click a window to raise it. Drag its title to move its last complete image.
The four buttons on the right resize, minimise, maximise or restore, and
close the window. Drag the resize grip to preview an outline. Release to
apply the change or press **Escape** to cancel. The taskbar on
the bottom row has a button for each window and brings hidden windows back.
Up to twelve windows can be open. When large ones fill the video memory, the
top line asks you to close or minimise one. Add `DRAG=LIVE` or `RESIZE=LIVE`
to `/SYS/BOOT.CFG` for continuous placement or resizing. A live resize can
discard text when the console shrinks.

**F9** switches between DESKTOP and a tiled workspace. **F10** opens
the Run box, **F11** cycles windows and **F12** cycles workspaces.
Run `make run-gui-v2-tiled` to start on MAIN. In an existing V2 session
use F9 or enter `desktop` in the Run box. To start there on your
own disk, set `SESSION=/BIN/GUI`, `DESKTOP=ON` and `THEME=FRIENDLY` on separate
lines in `/SYS/BOOT.CFG`. `TERM=ON`, as the default images set it, opens
shells and other console programs in TERM windows; `TERM=OFF` keeps the
older text panes.
All GUI run targets use volatile copies of the disk.

**About the system.** Click the gear at the right of DESKTOP's top line and
choose **About AEVUM** for the kernel's release, free memory and disk, the
frame rate and the uptime. The gear also lists the themes and the open
windows. In a tiled workspace enter `about` in the Run box.

**Desktop objects.** Right-click Pixel for its menu, and choose
**Make Shadow**. The new icon with a `>` badge opens the same program.
Right-click that icon and choose **Lisp Listener**. At the prompt, evaluate
`(read-text-file (car (cdr (cdr *object*))))` to see the shadow's own file.
The original ID appears in its `TARGET` field.

![Pixel's menu open over the desktop, beside its Properties window](../screenshots/object-properties.png)

To change an object's name or picture, right-click it and choose
**Properties...**, or enter `desktop pixel` at **F10**. Type the name,
click a picture and choose **Save**. **Cancel**, Escape and the close box
drop the changes. Ordinary files and folders show their details there but
cannot be changed.

**Files.** Click the **Files** icon to browse the disk. The folders are on the left,
and the chosen folder's contents are on the right. Double-click a folder or a file
to open it. Right-click an item for its menu, or the empty part of the list to make
a folder or paste. To move something, drag it onto a folder on either side.

![The Files window with a file's menu open](../screenshots/files.png)

| Key | Does |
| --- | --- |
| Return, Backspace | Open; go to the folder above |
| Ctrl+C, Ctrl+X, Ctrl+V | Copy, cut, paste |
| F2 | Rename |
| Delete | Move to the Trash. Inside the Trash: delete for good, after asking |
| Escape | Stop a drag or a copy |

A paste onto a name that is taken asks before anything is replaced. To undo a
deletion, choose **Trash**, right-click the item and choose **Put Back**. **Empty
Trash** cannot be undone. `/BIN`, `/SYS` and your own `DESKTOP` folder are
protected, so use a shell to change those. To go straight to a folder, enter
`files /DEMO` at **F10** or type a path in the window's own field.

Each user gets a [desktop folder](../../spec/abi/libgui-v1.md#v2-desktop-objects)
under `/HOME/<user>/DESKTOP`. Save a text file there and enter `desktop`
at **F10** to refresh. Click the file to edit it in EMACS.

**Object classes.** `desktop` at **F10** also has the class files in `/SYS/CLASSES`
read again. If one has a mistake the bar names it, as in `Bad class file NAME.CLS`,
and the other classes still work. `Object server not running` means that the
program named by `SERVICE=` in `/SYS/BOOT.CFG` has been missing for 5 seconds, and
`Object server not answering` that it runs but has given the desktop no class list. The
desktop works without it, so you can open that file and repair it.

Choose **New folder**, type `Projects` and press Return. Drag the Pixel
icon onto Projects. Right-click Pixel inside that folder and choose
**Pin to Desktop**. The new shadow follows Pixel across folders. Click
**Up** to go to the parent folder or drag an object onto **Up** to move it
there. Dragging moves valid `.OBJ` entries only. The
[object desktop design](../../archive/designs/2026-12-13-object-desktop-design.md)
covers identity, actions and the Lisp integration.

**Program the desktop.** Open Listener from a fresh V2 desktop. Enter each
form on one line. The first form creates an object for the supplied sprite.

```lisp
(desktop-add-sprite "hero" "/DEMO/HERO.PX")
(defparameter *sprite* (desktop-find "hero"))
(defmethod desktop-open ((obj sprite)) (desktop-name obj))
```

Click Hero. The Listener prints `"hero"`. Now enter
`(defmethod desktop-open ((obj sprite)) (pixel-edit obj))` and click
Hero again. Pixel opens the same image. The method handles every sprite
and its shadows while this Listener is running. Use `:quit` to return
clicks to the GUI. See the [Lisp desktop API](../../spec/lang/lisp-v1.md#desktop-listener)
for properties, invocation and making shadows.

The V2 image installs [the CORE compositor](../../spec/abi/libgui-v1.md#compositor)
at `/BIN/GUI`. The V2 desktop draws text, icons, controls and window
contents into indexed VRAM. The pointer and moving snapshot appear only
on the output page. The pixel processor draws text from tiles and moves
retained windows in bands. Windows cast two-tone shadows over
the wallpaper and other windows. Add `SHADOWS=OFF` to `/SYS/BOOT.CFG`
to disable them. Run `make test-compact-gui` for raster, input
and scrollback checks. Use `make bench-compact-gui` for [visible update
rates and latency](../../archive/research/gui-compact-pp.md). FPS counts GUI
updates per guest second and settles at zero when idle. `make bench-compact-music`
prints how soon MUSIC sounds and moves after Play, against targets.

Consoles keep [128 lines of scrollback](../../spec/abi/kernel-v12.md). Use the
scrollbar, the mouse wheel or Shift+PageUp and Shift+PageDown. Shift+Home
jumps to the oldest line. Shift+End or typing resumes live output.

Run `run afterglow` in the V2 GUI shell and press **Q** to return
to the same desktop. A [raster handoff](../../spec/abi/kernel-v14.md) gives
full-screen programs exclusive graphics access until they return or exit.
The V2 desktop runs on V2 only. `make test-compact-games`
exercises LOGO, RAILBALL, Robo-Soccer and ROBOMAZE on the hardware profile.
Run `make test-gui-v2` to check the desktop on V2. The reference benchmarks use
`make bench-gui-v2` for edge counts and `make bench-gui-drag` for moves, or
`make bench-gui-drag DRAG_ARGS="--live --theme WORK"` to measure live
placement in Workstation. See the [desktop measurements](../../archive/research/gui-drag.md).
`make bench-classes` times the object server's first scan of the class files, a rescan and one lookup, with 21 and
64 classes, and the desktop's start and memory with and without the server.
The obsolete `emulator_1` desktop remains available with `make run-gui-v1`.

## Application windows

**Application windows.** [LIBGUI](../../spec/abi/libgui-v1.md) lets a running
task open a window in the current GUI workspace. It draws into a shared back
image and hands it to the compositor with a 12-byte message payload.
Use `gui_present_rect` for a partial update which keeps the same writable
page. Swatches uses this to change its hover highlight.
Enter `run /DEMO/SWATCHES` in the MAIN shell on either desktop.
Press **T** to launch a virtual console alongside the pixel window with
[`gui_console_open`](../../spec/abi/libgui-v1.md#virtual-console-panes). Click
Swatches and press **Q** to quit. The new shell stays open.
[Swatches source](../../examples/gui/swatches.c) shows the complete client.
`make test-libgui` exercises the session on V2.
[LIBKIT](../../spec/abi/libgui-v1.md) builds on LIBGUI: themed windows with resizing, menus,
icon bars, trees, tabs, split views, dialogs and a file picker, which CREATE uses.
To build a LIBKIT program on the machine, open a shell on the desktop and enter
`cd /SRC/KIT`, `make`, then `./NOTES`. Type a note and press Enter or **Add**. Escape quits
and prints the notes in the shell. Copy the folder to `/HOME` to start your own program from
[its source](../../examples/gui/notes/notes.c).

## Applications

**[Logo turtle graphics](logo.md).** Open the **Logo** object, or press **F10**
and enter `logo`. Typing `LOGO` in a shell opens the same window, and full screen
when no desktop is running. Every screen shows the keys it takes. The general-purpose
`run-gui` targets discard changes on exit, so use
[a personal disk](logo.md#where-work-is-saved) to keep drawings. The
[Logo roadmap](../../archive/plans/2026-12-13-logo-roadmap.md) tracks the
milestones from personal workspaces to games, music and language support.

**[CREATE game studio](../../spec/tools/create-v1.md).** Start `make run-gui-v2`
and open CREATE from its desktop icon, or enter `create QUEST lisp` in a
shell on the desktop for a native Lisp game. Use `create ROBOT hc` for
HolyC32 or `create` for C. CREATE is a Developer Studio-style editor built
on [LIBKIT](../../system/libkit): its menus appear in the desktop's global bar
and an icon toolbar sits over the project tree and the documents. Documents
are tabs that can be split side by side: syntax-highlighted source, the map
painter, and sprite, tile and music views whose Import... buttons and
Project menu open a file picker. F5 builds and runs the game on LIBGFXCORE,
LIBSCENE2, LIBDRAW and LIBTEXT. A failed build fills the Output pane with
diagnostics, and a double click or Enter on one jumps to that line. Use
arrows or WASD to collect gems and Q to return. Ctrl+S saves in `/WORK`.
The launch target is volatile. For a persistent project,
[use a personal copy of the V2 disk](../../spec/tools/create-v1.md).
Run `make -j3 test-create` to exercise all three languages.

**[PIXEL Sprite Studio](../../spec/tools/pixel-v1.md).** In the floating shell of
`make run-gui`, run `pixel` for the animated cat or `pixel /WORK/HERO.SPR 16`
for a blank sprite. Draw on three layers, duplicate a pose with D and press
Space to preview the animation. Ctrl+C copies a selection as both pixels and
hex text to the [session clipboard](../../spec/abi/libgui-v1.md#session-clipboard).
Press S to save, T to export packed game tiles and Q to quit. Enter
`sprplay /WORK/HERO.SPR` (or `sprplay /WORK/PIXEL.SPR` for the cat) and
move with the arrows. Press Q to return to the GUI. The [game loop](../../examples/gui/sprplay.c)
is on the guest at `/DEMO/SPRPLAY.C`. See `help pixel` for shortcuts.

The run target
uses a volatile disk. To keep files between launches, copy `build/default.img`
once to a personal disk image and run `build/aevum-desktop --disk my.img build/kernel.c32n`
with that copy. `make test-pixel` checks editing and clipboard transfers.

**[MUSIC piano roll](../../spec/tools/music-v1.md).** Enter `music` in the MAIN
shell for a starter tune, or `music /WORK/LEVEL1.MUS` for a new score.
Drag notes across the grid and press Space to hear the loop. Choose one of
four synth tracks with 1–4, press W to change its waveform, S to save and
Q to quit. Replay with `music -play /WORK/LEVEL1.MUS`. Games can use the
same [player](../../system/music/score.h) as the editor. The guest includes
`/DEMO/SCORE.H` and [`/DEMO/LOOP.C`](../../examples/gui/loop.c).

## The shell

Type a program name or path directly at the guest shell. A bare name searches `/BIN`, `/DEMO`,
then the current directory. Commands such as `ls -l`, `mkdir -p` and `help hexdump` select the
packaged utilities directly. Use `|` to stream text through up to eight foreground commands, for
example `cat "Build Notes.TXT" | grep 'needs review'`. Single and double quotes keep spaces and
operators in the same argument. Use `""` for an empty argument, or `\|` and `\&` for literal
operators outside quotes. Direct commands and pipelines print nonzero exit codes. `run` also
prints the exit code on success.

Command lines wrap and hold up to 512 characters. Use Left and Right to move, Home and End
to jump, and Backspace or Delete to erase. Up and Down browse the last 32 commands from this
shell session. Moving down past the newest entry restores the draft and its cursor position.

Use `> FILE` to replace a file with command or pipeline output, or `>> FILE` to append.
For example, `cat NOTES.TXT | grep todo > /WORK/TODO.LOG` saves the matches, and
`ver >> /WORK/TODO.LOG` adds the version lines. Quote a destination name that contains spaces.

At the guest shell, `mem` shows installed RAM, page-pool usage, the largest free run, code pages
and the system heap. `hexdump /WORK/MAIN.O` recognizes the ÆVUM ELF object and prompts for
sections, symbols, relocations, or all three. Press Space or Enter to continue through the report.
Use `hexdump symbols /WORK/MAIN.O` for a noninteractive page. `sections` and `relocations`
also work as operations, and `--from INDEX` continues a table. Use `-r`, `-s OFFSET` or `-n COUNT`
to inspect raw bytes.

## Guest project workbench

```text
run find -fl /WORK *.HC
run grep -rn RenderScene /WORK
run lines /WORK/VIDEO.HC 15 22
run stat /WORK/VIDEO.HC
run cmp /WORK/BEFORE.O /WORK/AFTER.O
```

`find` walks a directory tree and matches names with `*` and `?`. Its `-l` output includes
file sizes and FAT change stamps, which match the versions returned by MCP `fs.read`.
`grep -rn` searches source trees for literal text and reports absolute paths and line numbers.
`lines` prints a numbered source range, and `stat` shows a path's type, size and version.
`cmp` checks whether two files have identical bytes and reports the first difference.
`run search /WORK RenderScene` adds a file version to each source match. Pass its next offset
to get the following page.
These commands work with any project on the guest disk. [Command reference](../../spec/tools/workbench-v1.md)

## File tools

The file tools ([ADR 0015](../../archive/adr/0015-system-utilities.md#utilities-in-build-order)) are programs in `/BIN`, one HolyC32 source each in `system/tools` that includes the shared helpers of `system/tools/tool.HC` and `path.HC`. The tools and the shell share their error texts in `system/include/error_text.HC`. Run them with `run NAME args`, or from any session with `TaskRunWith`. Each exits 0 on success and 1 on any error, prints a failed call as the shell does, `error: cannot VERB 'PATH': TEXT`, and prints `usage: NAME ARGS` for wrong arguments. Options come before operands, and `--` ends them.

| Tool | Action |
| --- | --- |
| `ls [-1Clt] [PATH...]` | Lists directories first, then files, in name order (or newest first with `-t`). On the console the names go in columns, with a `/` after a directory's; into a pipe or a file, one per line (`-1` forces one per line, `-C` columns). With `-l`, one line per entry: `d` or `-`, the size (bytes, then `K` or `M`), the change stamp and the name. A file PATH lists that file alone, and with more than one PATH each directory's listing follows a `PATH:` line. `ls` is not a shell built-in; it runs `/BIN/LS` |
| `cp SRC DST` | Copies a file, into DST/basename(SRC) when DST is a directory. It refuses a directory SRC and a DST that names SRC in any case, and reads the whole source before it writes |
| `mv SRC DST` | Renames or moves with `FileRename`, into DST/basename(SRC) when DST is a directory. A DST that names SRC in the same case is refused, and in another case only the case changes |
| `rm [-r] PATH...` | Removes files and empty directories, with `-r` a directory's contents first, depth first. It goes on past a PATH that fails and exits 1 if any did. It refuses the root and a last name of `.` or `..` |
| `mkdir [-p] PATH...` | Makes directories, with `-p` the missing ones on the way too, and an existing directory is then no error |

`make test-tools`, part of `make test`, runs them from the shell through MCP on a copy of the system disk, with a 40-byte mixed-case name and a 2 MiB file.

`help [NAME]` prints `/SYS/HELP/NAME.TXT`, or `INDEX.TXT` without a NAME, and `error: no help for 'NAME'` for a missing page. `system/help` holds one page for each program in `/BIN`, `SHELL` for its built-in commands too, with the usage line first and lines of at most 78 columns. A page can have any length: `help logobook` prints the whole Logo manual. The system disk carries the pages as `/SYS/HELP`. `make test-tools-help`, part of `make test`, lists `/BIN` and fails for a program without a page.
