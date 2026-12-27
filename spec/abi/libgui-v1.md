<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# LIBGUI v1

A program in an existing session can open a window, paint its pixels
and receive input. It can also start a shell or another program in a
[virtual console](kernel-v5.md#virtual-consoles). Both operations preserve
the caller's console and pipes. The GUI process owns the screen, layout, focus and palette. It uses
[message ports and shared RAM](kernel-v10.md) to communicate with clients.
The kernel sees ordinary messages and memory allocations.

## Compositor

V2 is the only graphics hardware. The V2 image installs the session at `/BIN/GUI`. The obsolete `emulator_1`
image, which the simulator still builds, uses the same client protocol and links LIBGFX. On V2 the compositor opens a
[CORE](libgfxcore-v1.md) 1024 × 768 session.
[LIBDRAW](libdraw-v1.md) draws borders, icons and pane images.
V2 composites text into the raster and draws the pointer last.
On the obsolete `emulator_2` profile the glyph plane draws text and the cursor. Display
Copper selects the wide title font. Only the glyph-plane backend can
publish a text change without a raster submission.

The compositor keeps converted glyphs in console ring order. An unchanged
console can repaint its entire pane from that shadow, including the cursor.
V2 moves only the columns that can differ when the trailing cells agree
in both glyph and colour. It includes the old cursor column in the move
and redraws the former bottom row to restore its interior opacity.
Runs of identical solid rows use a glyph fill with transparent side cells
where the background matches the pane body.

In tiled frames visible pane bodies share a screen-sized VRAM allocation. Layout changes
repack them. A shared window that has sent a draw list keeps a full image of its own
instead, as on DESKTOP, which the frame copies from. Pixel consoles upload changed spans rounded out to whole
words, and a shared window swap uploads its visible image. All uploads
finish before the first copy pins the allocation. The next raster page
reuses the same VRAM pixels. The compositor redraws both pages after
restoring its session from a full-screen loan. V2 has no fixed scene
engine to lease, so the legacy `scene` command remains unavailable.

### V2 floating desktop

The named frame `DESKTOP` uses overlapping windows. Other frames use the
existing split tree. The `desktop` command shows DESKTOP and F9 toggles
between it and a tiled frame. The GUI starts on MAIN unless booted with
`DESKTOP=ON` and benchmarking off. The desktop shares the session's
16 pane slots and allows up to twelve floating windows, including minimised
windows. A thirteenth open returns `KERR_NO_SPACE`, and the bar shows
`Close a window first`. The limit leaves tiled frames four slots, a readable
taskbar button for each window and, with MAIN as it starts, kernel ports to
spare. Each window takes one of the kernel's 20 ports, and so does each TERM in
a tiled frame, while MUSIC takes two, the GUI two and the object server one.
Other programs with ports of their own can use the rest up before twelve windows
are open.

A program the desktop started, from an object, the menus or the Run box, that
ends without a window is reported in the bar, whatever the bar shows. When no
port or shared block is left for a window, which its client finds before it can
ask the GUI, that is `No room for another window. Close one first`, and
otherwise `ended without a window:` and the program's path, however long it ran.
A program that cannot be started at all gives `could not start:` and its path. When the GUI refused the
window itself, it has said why and says no more. An object's program that ends
with exit code 0 is taken to have wanted no window, and so is one whose task
number another program has taken before the GUI looks.

On V2 each window other than a text pane has a picture in VRAM, one byte a
pixel of its image. Large windows can need more than there is, which is
about 3.7 MiB for all of them. A window that needs room then takes the
pictures of others, first those that are minimised or in a frame not shown,
then those covered whole. It takes only those it needs, and none when all of
them together would not make room:

- An open that finds no room for its picture that way returns
  `KERR_NO_SPACE`, and the bar shows `Close or minimise a window first`.
- A window already open, such as one restored, next takes the pictures of
  windows that show below it, the lowest first. A window that shows without a
  picture has a plain body, and the bar says once
  `No video memory for every window. Close or minimise one`. Its lists are
  accepted and not run.

A window whose picture went gets one again by itself, when it shows and a
window has closed, moved, changed its size or been minimised, and not at other
times. With `DRAG=LIVE` each step of a drag is such a move. One that draws with lists is then sent `GUI_EVENT_EXPOSE`, and keeps the
plain body until it draws. A window uncovered by one being dragged gets a
picture during the drag when there is room, but takes none from windows that
show until that one is let go. When there was none, it is tried again in that
drag only after a picture has gone. The desktop, its input and the other
windows go on throughout: no window's lists take the software path for want of
video memory.

A full-screen program's loan of the display loses every picture's contents. A
window that shows is drawn again at once. The lists of one that is minimised or
covered are accepted and not run until it shows. It then has a plain body, gets
`GUI_EVENT_EXPOSE`, and is complete once its client has drawn it.

Windows move in 8 × 16 cell increments between the frame bar and the
taskbar, which is on the screen's last row on V2, or the command line on
`emulator_2`, which keeps the bottom rows (below). No window, shadow or
drag covers the taskbar. New terminals start at 68 × 20 cells plus a title row.
Pixel windows start at the surface size rounded up to cells, subject to
the 192 × 80 minimum and 1024 × 736 maximum including the title (704 on
`emulator_2`). A window opens where it would above the bottom rows, so a
tall one opens at the top.
Clicking a visible part raises the topmost window at the pointer. F11
cycles in pane slot order. Dragging the title moves the window, and
dragging `[#]` changes its size. The controls `[_]`, `[+]`, `[=]` and
`[X]` minimise, maximise, restore and close. A minimised task keeps
running, and its taskbar button restores it (Global menu bar, below); on V2
the System Settings corner's window list does too. The compositor consumes title controls and the
corresponding button releases.

The obsolete `emulator_2` profile shows a glyph outline by default. Resize includes the
proposed pixel dimensions. Release applies the final snapped rectangle once. Escape cancels
the gesture and consumes the following release. The first matching
`DRAG=LIVE` or `RESIZE=LIVE` line in `/SYS/BOOT.CFG` independently enables
continuous placement or resizing. Other values select outlines. Live mode
applies at most one pending position per input batch plus the final release.
Escape restores the starting bounds. A live resize can already have sent
resize events and discarded text outside a smaller console. Object drags
show a label which inverts over an eligible folder.

On V2 the mouse reports positions from (0, 0) to (639, 479).
The GUI scales both axes to the endpoints of the 1024 × 768 raster before
hit testing. SDL performs the inverse mapping when generating board input.
V2 terminals reserve two side columns and a bottom row for borders.
A new 560 × 352 frame keeps its 68 × 20 text area. A maximised one
provides 126 × 44 cells. Pixel clients retain their full drawable area.
The V2 pointer shows the available title action beside its tip.
Move and resize keep their own badge throughout capture. All variants
share the same hotspot and 16 × 19 pixel footprint. FRIENDLY's taskbar
marks the active task in mint and minimised tasks in amber; on V2 the
System corner's window list checks the focused window and marks each
minimised one with `-`.

Text panes opt into [kernel scrollback](kernel-v12.md). V2 floating
terminals use the right border for a vertical scrollbar. Other terminals
with enough space display a horizontal slider in the title after scrolling.
Arrows step one row, the track steps a page with one row of overlap and
dragging the thumb selects a position. Wheel buttons 6 and 7 scroll three
lines over a console. The focused console consumes Shift with PageUp,
PageDown, Home or End for paging and jumping to either limit. Character
input returns to live output. The viewport hides the cursor in history
and follows the oldest retained line when its anchor expires.

The who line, which V2 does not have, reports GUI updates per elapsed
guest second. On glyph-plane displays a glyph update can count without a
raster publication. Idle turns and counter-only redraws are excluded.

### V2 Run box and messages

The V2 display has no bottom rows: no command line, mouse-documentation
line or who line. Tiled panes reach the screen's last row, and a tiled
frame's area is 128 × 47 cells. On DESKTOP that row is the taskbar (Global
menu bar, below), and the wallpaper and windows stop above it. The
command line is the Run box instead, a card 64 cells wide on rows 22 to 24,
centred across the screen, which F10 and the Desktop menu's `Run...` open:
its title `Run`, then `> ` and the line with the cursor, then the line's
message. It keeps the command line's behaviour: the built-in commands,
saved commands and programs, Tab completion and Up and Down through the
history. Return runs the line and closes the box, and Escape closes it and
forgets the line, taking Escape's character. A click elsewhere closes it
and keeps the line, and opening a menu closes it. On DESKTOP it is drawn
as a menu's card, which casts the window shadow; over a tiled frame it is
text on the card's colour, and the frame is drawn again when it closes.
Typing reaches the box, not a window, while it is open, and the input is
the GUI's own, so no client can supply a command line.

A message, such as `not found: NAME`, shows in the open box, or otherwise
at the right end of row 0, ending before the System corner on DESKTOP,
until the next message or about 5 seconds. It takes priority over the menu
bar's titles that would reach it, and a message longer than 64 cells loses
its tail. While a desktop object is
dragged, row 0 shows the folder hint there too. The V1 and `emulator_2`
displays keep rows 45 to 47 and the command line, mouse-documentation and
who lines as described elsewhere here. The frame rate and free disk the
who line shows there are in the About window on V2 (Global menu bar, below).

V2 moves show the complete window by default. The GUI raises it first,
copies the last composed rectangle to the idle tiled workspace in VRAM,
then repairs the area underneath. Further motion blits the same snapshot
to the output page. Release applies the position and pending damage.
Escape restores the old position. Resizing previews an outline. The
existing explicit live settings still request placement during the drag.

The desktop keeps full pixel images in VRAM on demand. Shared swaps
replace the image. Rectangle presents and pixel-console updates upload
the damaged area rounded out to words. The GUI defers cached pixel updates
while an outline moves and retains pending damage while the window is
minimised or completely covered. Tasks and IPC continue. Exposing or
moving a window reuses its texture and applies any pending changes.

The obsolete `emulator_2` profile accumulates raster damage independently on each page. V2
repairs one retained background and tracks the pending composite regions
for each output page. Moving adds the
destination and the exposed pieces of the old rectangle. The compositor
clips repairs against the current stack from front to back. It retains a
copy of the launcher strip in VRAM. Opaque terminal interiors need no
underlying raster content. Only the exposed edges and borders use it.
A layout change updates the matching glyphs after the raster publishes.
A theme or workspace change, display restoration or an overflow of the
24 rectangles per damage list triggers a full repaint. Friendly uses
palette entries 32–63 for its wallpaper. Workstation uses its solid background.

V2 has no glyph plane. The GUI keeps the painted background,
completed image and fallback text in three 768 KiB indexed surfaces.
A managed 4 bpp atlas and tile map supply 8 × 16 cells to the pixel
processor. Rows that exceed the sixteen style banks use software
expansion with a per-row transparent key. The cursor and previews are
applied only to the output page. The workstation artwork uses palette entries
64–95. FRIENDLY shows graphical buttons and icons, with the same title
hit regions as the obsolete `emulator_2` profile. The V2 session offers a
[one-shot raster handoff](kernel-v14.md) for full-screen programs.
Exit or explicit return causes a complete repopulation from RAM.
V2 does not support hold or resume.

The V2 floating desktop casts a two-tone shadow eight pixels to
the right and below each window, clipped to the desktop and hidden by
higher windows. The shadow occupies no client cells or hit area. Its
output colours use session palette indices 96–175 for light shading and
176–255 for deeper shading, each ordered by the source indices 0–15
then 32–95. Indices 16–30 are the desktop's smooth text shades (see
draw lists, type 17): under a shadow each takes the shade of its pair's
background (the 1/4 and 2/4 blends) or foreground (the 3/4 blend), so
shadowed smooth text is not anti-aliased. An overlap takes the darker shade once. The GUI reads the
first `SHADOWS=` line in `/SYS/BOOT.CFG`. Setting `SHADOWS=OFF` disables
shadows and the extra palette setup. Tiled panes do not cast shadows.

On the obsolete `emulator_2` profile the glyph plane is single-buffered. A lower terminal repaints from its
console shadow with the rectangles of higher windows subtracted from
each write. Only the front terminal can scroll directly in the glyph map.
The GUI owns stacking, capture and focus. The IPC messages and shared
memory layout are the same in both kinds of frame.

### V2 desktop objects

The V2 GUI creates `/HOME/<user>/DESKTOP` on first entry to DESKTOP.
Only a newly created folder receives the seven defaults: Shell, Files,
Pixel, Music, Create, Listener and Logo, whose `program` object runs
`/BIN/LOGO`, or focuses its window when it runs, and shows the turtle
icon. Removing one
or keeping an empty folder is valid. Re-entering the frame or running
`desktop` at F10 scans the whole DESKTOP tree and returns to its root.
`desktop ID` also selects the containing folder and page and opens the
object's Properties window. The cache holds up to 128 entries across all folders. Each
page shows eight siblings in disk order. Click Next to cycle pages.
Absolute entry paths must fit in 127 bytes. An unreadable directory,
an overlong path or a tree over capacity shows a diagnostic and no
objects, since partial lookup could hide duplicate IDs. Drawing never
reads the directory.

A regular file with a case-insensitive `.OBJ` suffix is a descriptor.
It holds five nonempty printable ASCII fields in the following order,
up to 320 bytes total. Use LF or CRLF, with the final newline optional.
Keys and class names are case sensitive. There is no quoting or evaluation.

```text
ID=pixel
CLASS=program
NAME=Pixel
ICON=paint
TARGET=/BIN/PIXEL
```

ID and NAME each hold up to 40 bytes. ID excludes spaces, slash and
an initial `@`. IDs compare with ASCII case folding across this user’s desktop tree.
CLASS and ICON hold up to 15 bytes each. A missing theme icon falls
back to the initial of NAME. TARGET holds up to 127 bytes.

| CLASS | TARGET | Open |
| --- | --- | --- |
| `program` | Absolute executable path | Start a client that manages its own windows |
| `console` | Absolute executable path | Launch in a new pane through the GUI program opener |
| `listener` | `/BIN/LISP` | Start a fresh native REPL |
| `folder` | Absolute directory path | Show it in the [file explorer](#file-explorer), or, when it is in the desktop tree, in the desktop icon column |
| `document` | Absolute file path | Open in EMACS |
| `sprite` | Absolute sprite path | Start Pixel with the path as one packed argument |
| `shadow` | Object ID | Follow references to the final object's action |

Ordinary `.SPR` and `.PX` files are sprites. Other ordinary files are documents.
Physical subdirectories open in the desktop icon column. A folder
descriptor such as Files opens the file explorer. In a new folder its target is `/`. The desktop never
follows descriptors during enumeration. Click Up to return to the parent.
New folder fills an empty command line with `desktop mkdir ` and opens
the Run box on V2. Type one valid name and press Return to create it in
the displayed folder.
Directory and ordinary file IDs are `@` followed by their path relative
to DESKTOP. Renaming these entries changes their IDs.

A descriptor keeps its ID across renames and moves within the tree.
Drag a valid descriptor onto a visible subdirectory or Up to move it
and show its destination. Dropping over a window cancels the drag.
The GUI checks the source and destination directory change stamps
against the scan before calling FileRename. The stamp checks and
rename are separate kernel calls. An occupied destination is refused.
Moving an entry outside the desktop tree breaks references until the ID
returns. The GUI does not drag ordinary files or directories.

Click to open. A click within 500 ms of the last click that opened an
object, or of a click ignored this way, opens nothing, so a double click
opens once. Right-click an exposed object for its menu:

| Item | Effect |
| --- | --- |
| Open | As a click |
| Make Shadow | Creates a shadow in the current folder |
| Pin to Desktop | In a subfolder only: creates a shadow at the root and switches to its page |
| Lisp Listener | Opens a Listener with the object selected |
| Properties... | Opens the object's Properties window |

A left click on an item chooses it, as do Up, Down and Return. Escape
or a press elsewhere closes the menu and does nothing else, and a right
press on another object opens that object's menu. The menu also closes
when the objects are scanned again or the theme changes. On V2 it is an
image with an icon for each item, kept above the taskbar and inside the
screen. A display without the compact desktop shows it as text cells.

The Properties window is a program, `/BIN/PROPS PATH`, that the desktop
starts with the absolute path of the object's file. The desktop keeps
one window for each object and raises it when it is asked for again. The
window shows the picture, name, class, target, ID and file. For a valid
descriptor it can change NAME and ICON. The other fields keep their
values, and no other kind of entry can be changed.

A shadow has a `>`
badge and a separate `LINKn.OBJ` entry with a new ID and the resolved
target's ID, name and icon. Name and icon are snapshots. Malformed entries,
duplicate IDs, missing references and cycles have a `!` badge. Their
menus offer Properties and the Listener only, and a click opens
Properties, which shows the reason. Launch checks the target path again.

The menu's Listener opens a fresh native Lisp console. The GUI
queues a quoted list of strings as `*object*` in that new console only.
The elements are the selected ID, class and absolute **entry** path.
A shadow supplies its own metadata. A malformed descriptor supplies
an empty ID and class `invalid`. Quotes and backslashes are escaped.
An initialisation longer than the 256-event console queue is refused.
The Listener icon starts the [desktop REPL](../lang/lisp-v1.md#desktop-listener)
without an initial selection.

### Desktop automation port

The V2 GUI owns `desktop.v1`, separate from the LIBGUI window port.
It accepts one synchronous request per frame. The caller creates a fresh
shared [DesktopRecord](../../system/gui/desktop_protocol.h), zeroes it,
fills the inputs and sends the four-byte handle. Requests 8 to 10 take a
`DesktopEntry` from the same header in its place, and 11 and 12 a `DesktopFile`. It keeps the mapping
unchanged until the reply. The GUI snapshots inputs, rejects handles
retained for clipboard or windows and closes its mapping before replying.
The reply type is a signed kernel-style result, zero on success, with no
payload. On success the record holds the selected object's current data.
Release the caller's shared handle on every path.

| Request | Input | Result |
| --- | --- | --- |
| 1 Find | ID | Object snapshot |
| 2 Inspect | ID | Select the containing page and open the Properties window |
| 3 Open | ID | Built-in action of the resolved target |
| 4 Shadow | ID and folder | New shadow snapshot |
| 5 Event | Entry change stamp | Current snapshot of the clicked target if the revision still matches |
| 6 Edit | ID | Built-in document or sprite editor |
| 7 Add sprite | ID and absolute .SPR or .PX path | New root sprite descriptor and snapshot |
| 8 Read | Path | The entry of the object with that file, broken or not |
| 9 Change | Path, stamp, name and icon | Descriptor rewritten with the new NAME and ICON, and its entry |
| 10 Activate | Path and stamp | The object opened as by a click, and its entry |
| 11 Launch | Path and how | The file opened |
| 12 Where | None | The folder the explorer should show, the user's home folder and a number |

The record has two 128-byte strings for ID and folder, a 32-bit stamp,
then class, path, target, label and resolved ID in arrays of 16, 128,
128, 41 and 128 bytes. Strings are NUL terminated. Requests use the
[existing kernel primitives](kernel-v10.md). The GUI accepts actions on the
active desktop and defers to pointer capture and display loans by
returning busy where appropriate.

A `DesktopEntry` holds the absolute path of the object's file in 128
bytes, the 32-bit change stamp, a 32-bit flag that is set when Change can
be used, then name, icon, ID, class, target, the name of a shadow's
object and the reason it is broken in arrays of 41, 16, 128, 16, 128, 41
and 24 bytes. A path finds an object that no ID can, such as a broken one.
The path must be that of an object the desktop has scanned, or the result
is `KERR_NOT_FOUND`. Change and Activate return `KERR_EXISTS` when the
file is not the version that the stamp names. If the file changed since
the scan, the desktop scans again first, so the next Read is current.
Change returns `KERR_INVALID` for an entry that cannot be changed and for
a name or icon that is empty, too long or not printable ASCII, and
`KERR_NO_SPACE` for a full disk, which leaves the file as it was.

A `DesktopFile` holds an absolute path in 256 bytes, the home folder in 64
and a 32-bit word. For Launch the word says how: 1 by the class whose
`FILES=` has the suffix, 2 in EMACS, 3 as a
program from the Run box, 4 as the icon of the desktop object with that
file, and 5 in that object's Properties window. The result is
`KERR_NOT_PROGRAM` for 1 when no class has the suffix, `KERR_NO_SPACE`
when no window is left, and `KERR_NOT_FOUND` for 4 and 5
when the desktop has no such object.

#### File explorer

The desktop keeps one window of `/BIN/FILES` and brings it back when a
folder is opened. It then posts the menu command `FFFF01h` to it. The
program asks Where for the folder, both then and when it starts. The word
Where returns changes with each folder the desktop asks for. A program
that the desktop did not start is told `/` and 0.

Interactive opens resolve shadows before checking for a named port
`desk.<class>` in lower case. A live handler gets a one-way type 5 post
with a four-byte stamp. It uses request 5 to retrieve the object.
An entry edited, removed or moved after the click cannot silently redirect
that event to a new entry at the same slot. If the queue is full the GUI
reports busy. If the handler is absent the native action runs. The GUI
never waits for a callback. Ports are cooperative session resources and
do not authenticate tasks.

## Using the library

Include [aevum_gui.h](../../compiler/runtime/include/aevum_gui.h) and link
`/SYS/LIB/LIBGUI.O` with libc. Start with a zero-initialised `GuiWindow` in
the task that will own it. The same task makes all calls, but for `gui_wake`, which another thread
of the program makes (below). Do not copy a live
window or change its fields. Each task can have one pixel window and multiple console panes.

| Call | Result |
| --- | --- |
| `gui_open(&w, title, width, height)` | 0 once the GUI has mapped the images and focused the pane |
| `gui_pixels(&w)` | Writable back image, or NULL for an empty window, one closed by the user or one without images |
| `gui_present(&w)` | 0 once the GUI accepts that image and releases the previous front |
| `gui_present_rect(&w, x, y, width, height)` | 0 after copying this rectangle to the current front, keeping the writable page |
| `gui_present_pair(&w, rects)` | Copy two rectangles from the same writable page in a single message |
| `gui_poll(&w, &event)` | 1 with an input word, 0 if empty, or a negative error |
| `gui_receive(&w, &event, wait)` | As `gui_poll`; with `wait`, after blocking until a message arrives, and 0 for a wake |
| `gui_wake(&w)` | 0 once a wake is posted to the window's port, or the port's error |
| `gui_ask(service, &msg)` | `MsgSend` of a request made once, tried again for about a second while the GUI's queue is full. A program that asks again and again, as LIBKIT does for the theme's stamp, sends once and leaves a full queue to the next time |
| `gui_close(&w)` | 0 after closing and releasing local resources, including after a user close |
| `gui_open_kit(&w, title, width, height, min_w, min_h)` | As `gui_open`, for a resizable window on DESKTOP |
| `gui_open_drawable(&w, title, width, height, min_w, min_h)` | As `gui_open_kit`, for a [window without images](#windows-without-images) |
| `gui_use_pixels(&w)` | 0 once such a window has two blank images, or at once when it has them |
| `gui_alive(&w)` | Whether the window is open and the user has not closed it |
| `gui_resize(&w, width, height)` | 0 once the GUI shows blank images of the new size and the old ones are freed |
| `gui_draw(&w, words, count, continues)` | 0 once the GUI has run count words of drawing commands into the window's image |
| `gui_surface_load(&w, pixels, stride, width, height)` | The handle, above 0, of a [surface](#surfaces) holding a copy of the pixels |
| `gui_surface_file(&w, path, offset, width, height)` | As `gui_surface_load`, from a file's bytes at offset, in rows of width, a multiple of 4 |
| `gui_surface_free(&w, surface)` | 0 once the GUI has forgotten the surface |
| `gui_surface_stock(&w, which, &info)` | 0 with the handle, size, key and count of a surface every window shares |

The nonempty title is at most 31 bytes. Width is a multiple of four from
4 to 1024. Height is 1 to 768. Images are rows of palette indices, one byte
per pixel and exactly `w.width` bytes per row. The first 16 colours follow
the session theme. On V2, indices 16–30 are reserved by the desktop for smooth text shades: their
colours change as smooth styles come and go, so a client image should not use them. On DESKTOP a new window opens in front. In a tiled
frame the GUI splits the focused pane along its longer side or fills an
empty frame. It clips the fixed image to the body under the title
and fills any unused area in the theme's body colour. Resizing changes the
viewport. It preserves the image dimensions.

A program can wait for its window's input instead of polling for it. `gui_receive` with `wait`
blocks the owning task until a message reaches the window's port. Something the GUI does not post,
such as a change in a console the program shows, can still end that wait: another thread of the
program (`TaskSpawnFn`) calls `gui_wake`, which posts an empty message to the port. `gui_receive`
returns 0 for that wake, where `gui_poll` returns `KERR_INVALID` for any message the GUI did not
send. A program that wakes itself so must take every wake with `gui_receive` before it polls with
`gui_poll` again; `/BIN/TERM` does so (`system/term/wait.c`).

### Resizable windows

`gui_open_kit` opens a window whose image follows its size, as LIBKIT's
window host uses it. It takes the same title and width rules as `gui_open`,
a height from 1 to 736 and a least body size: `min_w` from 4 to the width
and `min_h` from 1 to the height. The window opens on DESKTOP. When MAIN or
another tiled frame is showing, the GUI shows DESKTOP first, as F9 does,
and F9 returns to that frame. A request the GUI refuses leaves the frame
shown as it was.

The exception is `/BIN/TERM`. Started by the desktop while a tiled frame
is showing, from the command line or as a console window (below), it gets a reserved tile: the split of the focused pane that
any program would get, empty under a title of its task name. The first
`gui_open_kit` from that task, or from a task it started, fills the tile
in whatever frame holds it, and the frame shown does not change. The GUI
then posts the resize event below with the tile's body, the tile less its
16 pixel title, at once when that differs from the opening image, and
again whenever a split, a close or a divider changes the tile's size. A
body under the least body is reported at the least body, with the width
rounded up to a multiple of 4, and is clipped. A tile that no window claims within 5 seconds,
or whose task ends first, closes. On DESKTOP, `/BIN/TERM` opens as any
other program does, as a floating window and with no text pane of its own.

With `TERM=ON` in `/SYS/BOOT.CFG` (and no `BENCH=`), console windows are
TERM windows: the boot shell of each new frame, `split`'s SHELL, and a
program run from the command line or a desktop object that would get a
text pane run as `/BIN/TERM [--type TEXT] program args...`, the arguments
packed so that each keeps its spaces. A Listener object's form reaches
Lisp as `--type`, which TERM types to its program once it runs. Logo, the
programs `/SYS/PIXELS.TXT` lists, `gui_console_open` and the rescue
console keep their own panes, and when `/BIN/TERM` does not start, the
text pane opens instead. `TERM=OFF`, or no `TERM=` line, keeps text panes.

A tiled pane's body reaches 1024 × 736 on the V2 display, a frame's whole
area under a 16 pixel title: 736 is the largest height `gui_open_kit` and
`gui_resize` accept, V2's limit, which a TERM tile can be told. A desktop
window's body, the part under its 16 pixel title, is at most 1024 × 720
there: the zoomed window is 1024 × 736 including the title, between the
menu bar and the taskbar on the screen's last row. On the obsolete
`emulator_2` profile, which keeps the command line, a window's body is at
most 1024 × 688 (the zoomed window is 1024 × 704). On either, a window
opened with taller images opens at the tallest body and is told it at
once with the resize event below, unless its least body is taller still:
then it is told nothing and its image is clipped to the window. Dragging
`[#]` stops at the least body rounded up to whole cells, 8 pixels across
and 16 down, at no less than the desktop's 192 × 80 window and at no more
than the tallest window, so it never reaches the taskbar. A window opened
with a least body of 320 × 200 stops at a body of 320 × 208.

When the release of `[#]`, a zoom with `[+]` or a restore with `[=]` leaves
the body a different size, the GUI posts the resize event word
`0x0B000000 | height << 11 | width` with the new body size. A move, an
Escape that restores the old bounds, minimising and the live steps of a
`RESIZE=LIVE` gesture post nothing. The GUI posts the event again on each
turn while the window's port is full. Until the client replaces its images
the window shows the old image, clipped, in the theme's body colour beyond
it. The opening body is the image size rounded up to whole cells, and the GUI does not post a resize
event for the difference. A client therefore opens with a width that is a multiple of 8 and a height
that is a multiple of 16, so that its image and the body agree from the start and show no strip of
the body colour. LIBKIT's `kit_window_open` rounds its size up this way and reports the result in
`w.width` and `w.height`.

The close box `[X]` of a resizable window asks before it closes: the GUI
posts the close-request word `0x0D000000` (`AEVUM_EVENT_CLOSE`, type 13,
no payload) and leaves the window open, raised and focused. The client
closes its window with `gui_close` when it is ready, or keeps it, for
instance to ask whether to save first. LIBKIT decodes the word as
`KIT_EV_CLOSE` for the root object and closes the window itself when the
root does not take it. A client that keeps its window answers by
presenting an image; LIBKIT does so for every request the root takes, as
for any event the root consumes. The GUI closes the window at once, as it
does a fixed window, when the client's mailbox is gone. While a request is
outstanding, that is until the client presents an image, a further press of
the close box closes the window only when 3,000 ms (`TimeMs`) or more have
passed since the request, as a client that has stopped would not present.
An earlier press, such as the second click of a double click, keeps the
window and does not post the word again while the request is outstanding. A
present ends the request, so a press after one posts the word again; a client
must therefore treat a repeated request as the same request. A
request that finds the window's input backlog full is not posted and the
window stays; each later press within the 3,000 ms tries to post it again,
and a press after them closes the window if the client has still presented
nothing. A press after the client has presented asks again, as the first
did. A task that ends without closing its window loses it within a second,
as before.

`gui_resize` creates and maps a zeroed range for two images of the new
size, which need not be the posted one, and asks the GUI to use it. On
success it releases the old range and updates `w.width` and `w.height`.
The GUI shows image A of the new range and the client writes image B.
Reacquire `gui_pixels` and draw a whole image. On failure, including
`KERR_BUSY` while the compositor still holds the previous image's
texture, the old images stay in use. A window opened with `gui_open`
cannot be resized, and on the obsolete `emulator_1` profile, which has no DESKTOP,
`gui_open_kit` opens an ordinary fixed window that `gui_resize` refuses.

### Windows without images

`gui_open_drawable` opens a resizable window that its program draws with lists (`gui_draw`) and nothing
else. The GUI keeps its image in video memory only, and neither side has a copy in RAM: the window shares
20 KiB with the GUI, where an 800 × 640 one with images shares 1,040,388 bytes. LIBKIT opens every window
so. It behaves as a `gui_open_kit` window except that:

- `gui_pixels` is NULL, `gui_present`, `gui_present_rect` and `gui_present_pair` fail with `KERR_INVALID`, and
  so does a list with `PIXELS` or `KEYED`. `gui_alive` says whether the window is still open.
- It shows the theme's plain body colour until its first list, and again after each `gui_resize` until the next,
  and wherever that list draws nothing. `gui_resize` names only a size and changes no range. The program then
  draws the whole window without being asked.
- When the image is lost, as after a full-screen program or for want of video memory, the window shows the plain
  body until the program has answered `GUI_EVENT_EXPOSE`. A tile that finds no video memory does the same, with
  the message a DESKTOP window gives, where a tile with images is drawn in software.

`gui_use_pixels` gives such a window two blank images. From then on it is as `gui_open_kit` leaves one, for good.
LIBKIT does so for a window put in pixels. Only V2 has these windows: the obsolete profiles refuse them with
`KERR_INVALID`, and LIBKIT then calls `gui_open_kit`.

### Global menu bar

On DESKTOP with the workstation look (FRIENDLY on the compact V2 display),
row 0 is the menu bar of the focused window, with the System Settings corner
at its right end. Other frames, and DESKTOP in other looks, keep the frame
bar, which holds only the frame buttons; on the V2 display DESKTOP's frame
bar ends with the System Settings corner in every look, so its window list
is always a click away. No frame shows a Logo button any
more: Logo is the desktop object `LOGO.OBJ` and the `logo` command.

DESKTOP's taskbar is on the screen's last row, row 47, on V2 and on row
46 on `emulator_2`, in every theme; tiled frames have none, and on V2 their
panes take that row. It starts with the frame switch: `MAIN` (pixels 0 to
47), which shows MAIN, and `DESKTOP` (48 to 119), drawn pressed because
DESKTOP is shown, so a click on it changes nothing. A button for each
window follows from cell 16, every 18 cells, 136 pixels wide, in pane slot
order, so buttons stay put when the stacking order changes. With more than
six windows the 112 cells are shared out evenly, whole cells to a button and
no gap between them: twelve windows have 9 cells each and six letters of
their names. A click on a
window's button focuses and raises it, restoring it when minimised, and
minimises it when it is already focused. The Desktop menu lists every
other frame, so each is a click away from DESKTOP, the System Settings
corner lists the windows too, and F12, F9 and the `frame` command still
reach every frame.

A window describes its menus with menu set (type 15, `GuiMenuSet`): its
current image handle and a `KSharedRange` holding a 32-bit count, then that
many 44-byte `GuiMenuItem` records in bar order. Each record is a depth
byte, a flags byte, a 16-bit `key_label` that is 0 in v1, a 32-bit command,
a 24-byte label and a 12-byte key label, each label zero-terminated within
its field. Depth 0 is a menu title and depth 1 an item of the title before
it. Flags are disabled 1, checked 2, separator 4 and application 8. Only
the first record may be the application record, at depth 0 with flags
exactly 8 and a label naming the application. A title has no flags and a
nonempty label, in which `&` before a letter marks the Alt letter. Items
may come only after a title. At most 128 records fit, so the range is at
most 5,636 bytes and must be exactly `4 + 44 × count` bytes. A count of 0
removes the window's menus.

The GUI copies the range, releases its mapping before replying and checks
the copy. A malformed tree, a range that is a window's images, a launch
record or the clipboard item, or another task's window gets
`KERR_INVALID`, and an unknown handle `KERR_NOT_FOUND`; the previous tree
stays. A valid tree replaces the window's and takes a new generation. A
tree lapses when its window closes. Commands keep their low 24 bits. LIBKIT
wraps the message as `kit_menu_begin`, `kit_menu_title`, `kit_menu_item`,
`kit_menu_separator`, `kit_menu_send` and `kit_menu_enable` (kit.h).

The bar shows, from column 1, the application name in bold, then each
title after a blank with its Alt letter underlined. Titles that would
reach cell 123, next to the gear, are left out. A window without a tree,
and every text pane, shows the desktop's own `Desktop` menu, with no
application name: `Run...`, with the key label `F10`, opens the Run box
as F10 does; `New Shell` opens a shell window; `New Frame` makes and
shows the first of `FRAME2`, `FRAME3`, ... that no frame is called, as
`frame NAME` does, and is disabled once all 16 frames exist; `Close Pane`
closes the focused window as its close box does, so a client that takes
the close request is asked first, and does nothing when nothing has the
focus; `Arrange Windows` cascades the visible unzoomed windows from the
top left; and a `Show NAME` item for each frame other than DESKTOP, in
frame order, shows that frame. The menu is rebuilt when the frames change,
which closes it if it is open.

A left press on a title opens its drop-down under it, and a press on the
open title closes it. The drop-down is a bevelled card in the theme's
`bar` role with one 16-pixel row an item, at most 43 rows. The highlighted
item is in `select` and `select_ink`, a disabled item in `dark`, a checked
item has a `*` before it and a separator is a bevelled line. Key labels are
right-aligned and are text only: the window still handles its shortcuts.
The card casts the window shadow above every window. Moving over another
title opens that menu, and over an item highlights it. Releasing the left
button over an enabled item chooses it. A press anywhere else closes the
menu, and the GUI takes it and its release.

Alt with the Alt letter of a shown title opens that menu. The GUI then
takes that key's press and release and the letter's next character event,
in either case. Every other Alt combination reaches the window. While a
menu is open the GUI takes every key and character: Up and Down move the
highlight over the enabled items, Left and Right open the neighbouring
menu, Enter chooses the highlighted item, or closes the menu when none is,
and Escape closes it; it also takes the release of each of those keys and
the character of Enter or Escape. F9 to F12 close the menu and keep their
usual meaning, so F10 still opens the Run box. The modifier keys always
pass.

The System Settings corner is a gear on a raised button at pixels 996 to
1019 of row 0: icon 17 (`KIT_ICON_GEAR`) of the toolbar icon atlas, or the
theme's `settings` icon drawn in the `ink` role when the atlas is missing.
A left press on it opens its drop-down, the same card as a menu's,
right-aligned at the screen's edge, and the button shows pressed while the
card is open; another press closes it. The card lists each `NAME.THM` in
`/SYS/THEMES` as `NAME`, in name order, with the shown theme checked, then,
after a separator, each of DESKTOP's windows by its title's name in pane
slot order, with the focused one checked and each minimised one marked
with `-`, then a separator and `About
AEVUM`. The card is built as it opens, so it lists the windows whichever
window's menus the bar shows. Choosing a theme switches to it as the
`theme` command does. Choosing a window raises and focuses it, and shows it
again when it was minimised. `About AEVUM` shows the About window, below.
The corner's card follows the menu rules above except that Left and Right do
nothing in it and it belongs to no window, so a focus change leaves it open.
The full Settings notebook is later work.

The About window is `/BIN/ABOUT`, a LIBKIT program titled `About AEVUM`,
which the GUI starts by a path of its own; no client chooses it. It shows
the kernel's release, the display, free memory of the RAM installed, the
free disk, the desktop's frame rate and the time since boot, reads them
again once a second and draws only those that changed. A figure whose
source does not answer has no row. OK, Return, Escape and the close box
close it. The GUI keeps one: choosing `About AEVUM` while the window it
started is open raises and focuses that window, showing it again when it was
minimised, and does nothing while the program is still starting. The
command `about`, from the Run box, does the same from any frame, as does a
desktop object whose target is `/BIN/ABOUT`. A shell runs the program itself,
as any other: its window is a separate one, which the corner does not raise. A tiled
frame has no System corner, and the window opens on DESKTOP as every
resizable window does, so `about` in MAIN shows DESKTOP and F9 goes back.
With twelve windows open the message is `Close a window first`. When the
program is missing, the corner's message is `could not start: /BIN/ABOUT` and
the Run box's `not found: about`, as for any command. When it ends without a
window, both show `ended without a window: /BIN/ABOUT`, or that there is no room for
another window ([V2 floating desktop](#v2-floating-desktop)).

While a full-screen program has the screen the GUI sees no input. Each turn
of a loan it forgets both Alt keys and every key whose press the menu took,
so a release lost during the loan can neither leave Alt held nor swallow a
later release.

Choosing posts the menu event word `0x0A000000 | command`
(`AEVUM_EVENT_MENU`, type 10) to the window, which LIBKIT decodes as
`KIT_EV_MENU`, but only when the window is still the one the menu opened
for and its tree's generation is still the one the menu opened with. The
GUI also closes an open menu whose window sends a new tree, closes or loses
the focus, so a stale item is never chosen. A command that finds the
window's event port full waits in its backlog with the other input.

The desktop's [Logo object](../tools/logo-v1.md), `LOGO.OBJ`, and the
`logo` command launch the client directly and let it open a single shared
window; opening Logo again focuses that window. In tiled frames the
compositor can shift the divider or use the other split direction to fit the requested
image and title. Other clients retain the ordinary half split.

For a full swap, write an entire image through gui_pixels. A successful
gui_present hands that image to the GUI. Stop writing through the old
pointer and call gui_pixels again to get the other page. It may contain
an older image.

For a partial update, write the relevant pixels at their normal positions
in the writable page and call gui_present_rect. Use nonnegative coordinates
and positive dimensions wholly within the image. No alignment is required.
The server copies just those bytes into the current front before replying.
The client keeps its writable page and can immediately reuse it. Bytes
outside the rectangle on that page can be stale. Rebuild the full page
before a subsequent full swap. Invalid rectangles return KERR_INVALID
without changing either page. An older GUI that does not recognise the
request also returns KERR_INVALID.

A paired update takes eight signed words, two consecutive sets of x, y, width
and height. The server checks both rectangles before copying either. The same
page ownership and reply rules apply. A server that accepts only a single
rectangle rejects the longer message with KERR_INVALID.

The GUI can read its front image again after a resize, frame switch or
screen loan. Both replies acknowledge acceptance. They make no guarantee
about scanout or whether a newer image will replace the current one
before it becomes visible.

Input uses the existing 32-bit keyboard, character, motion and button event
words. Keyboard input follows focus. Motion is relative to the top left
of the pane body. Check against the image dimensions before indexing because
the pointer can be over the margin. GUI shortcuts remain with the session.
The GUI coalesces motion between buttons or keys within a frame. The
window receiving a left press gets its release even outside the pane.
When a pixel window gains the keyboard, by a click, F11, a new window or the
command line (the Run box on V2) giving it back, the GUI posts the focus word
`0x0E000001` (`AEVUM_EVENT_FOCUS`, type 14), and `0x0E000000` when it loses
the keyboard to another window or the command line. A client that tracks modifier keys
forgets them on a loss, since their releases go elsewhere. LIBKIT decodes
the word as `KIT_EV_FOCUS` with `pressed` set for a gain.

Drain input regularly. The port holds eight events. The GUI keeps the
latest motion and a captured release until the port takes them. Every other
word, keys, characters, buttons, menu commands, close requests and focus
changes, goes in order: what the full port cannot take waits in the
window's backlog of 64 words, and each frame the GUI posts the backlog, oldest first, as far as the port has room,
then the latest motion and then the release. A motion or release still
waiting when another word comes enters the backlog before it, so the window
sees every word in the order it happened. Once 64 words wait, a further word
is dropped until the client drains its port. Closing the pane sets a
separate shared word so a full event queue cannot lose the close indication.

## Virtual console panes

Call `gui_console_open(NULL, NULL, NULL)` to open a shell and leave the pane
under desktop control. There is no prerequisite pixel window. To control a
console from the launching task, pass a zero-initialised `GuiConsole`.

| Call | Effect on success |
| --- | --- |
| `gui_console_open(&pane, path, args)` | Start the program in a new, focused text pane |
| `gui_console_focus(&pane)` | Show its frame and focus the pane |
| `gui_console_close(&pane)` | Close the pane and its program tree using the desktop's close operation |
| `gui_console_detach(&pane)` | Drop the caller's control and leave the pane running |

All four calls return zero on success. A NULL path selects `/BIN/SHELL`.
Otherwise pass an absolute program path of up to 127 bytes. The optional
argument string is at most 255 bytes and uses [TaskRunWith](kernel-v1.md#programs)
parsing. The GUI opens a text pane even for a program mentioned in
`/SYS/PIXELS.TXT`. On launch failure the GUI returns the loader error,
frees the provisional console and preserves the original layout and focus.

The GUI owns the console. It launches the program with that console as its
standard input and output, routes keyboard input there when focused, and
draws the text grid and cursor. A divider drag changes the actual cell
dimensions and generates the usual [resize event](kernel-v6.md#console-events).
The shell reflows its pending edit. As with command-line panes, the contents
remain visible with the exit status after the program ends. Closing the
pane through the desktop ends its program tree. Closing the launcher's
pixel window or exiting the launcher leaves the console running.

`pane.console` and `pane.task` record the initial console and program IDs.
Both IDs can be reused. Keep the complete record in the launching task and
never edit or duplicate it. For a controlled launch the caller retains one
4 KiB page until close, detach or task exit. Detach is local and works even
if the GUI has stopped. Focus or close after the user removed the pane
returns `KERR_NOT_FOUND`. Close releases the caller's reference on success
and on that error. Detach or close before reusing the record.

## Session clipboard

Any task can use the clipboard while the GUI runs. No window is required.
One item can carry up to four representations totalling at most 2 MiB.
Each has a unique nonzero 32-bit type and a positive byte count. Applications
can agree on new types without changing the GUI or kernel.

| Call | Result on success |
| --- | --- |
| `gui_clip_copy(parts, count)` | 0 after replacing the entire item |
| `gui_clip_list(formats, capacity)` | Number of formats in publication order, zero if empty |
| `gui_clip_read(type, dst, capacity)` | Byte count of the requested representation |
| `gui_clip_read_head(type, dst, capacity)` | Byte count copied: the representation's first `capacity` bytes at most |
| `gui_clip_clear()` | 0 after releasing the current item |

Each `GuiClipPart` gives the type, size in bytes and source address.
LIBGUI copies these bytes once into a fresh shared allocation. The GUI
retains the allocation before replying, so the publisher can reuse its buffers
or exit. A failed publication leaves the previous item available. Only the
directory crosses the port. The GUI neither parses nor copies the payload.
A reader maps the snapshot briefly and copies the requested bytes into its
own buffer. Clients must treat published memory as immutable. The system
relies on cooperative tasks. Any session client can read, replace or clear
the item. It expires when the GUI exits and stays local to the guest.

List capacity counts `GuiClipFormat` entries (type and byte size). Read
capacity counts bytes. Pass NULL as the output to query the required
count. An undersized buffer returns `KERR_NO_SPACE` without partial output.
`gui_clip_read_head` is the one call that copies part of a representation: it
copies the first `min(size, capacity)` bytes and returns that count. Its
output may be NULL only with a capacity of 0, which returns 0 when the format
is present; otherwise NULL returns `KERR_INVALID`.
An absent format or service returns `KERR_NOT_FOUND`. Malformed offers
return `KERR_INVALID`. Each call sees the current item independently.
If the item disappears before mapping, read returns `KERR_BUSY` and the
caller can retry. Allocation and transport errors propagate.

- `GUI_CLIP_TEXT` (0x54455854) holds text bytes without a terminating NUL.
  The shell copies or cuts the draft with Ctrl+C or Ctrl+X. Ctrl+V inserts
  at the caret, mapping CR, LF and tab to spaces. It rejects other bytes
  outside printable ASCII or a result longer than 512 characters.
- `GUI_CLIP_PXL8` (0x50584c38) holds two little-endian unsigned 32-bit
  dimensions, width then height, followed by tightly packed rows of
  one-byte session palette indices from top left. No palette is embedded.
  [PIXEL Sprite Studio](../tools/pixel-v1.md) accepts rectangles up to the
  current canvas dimensions (8, 16 or 32 per side) and indices 0 to 15. It publishes both PXL8 and uppercase hexadecimal
  rows separated by LF. When PXL8 is absent it accepts rectangular hex text
  in either case with an optional final LF. A saved `.PX` file is 16 rows
  of 16 hex digits, each followed by LF.

## Pixel window errors and lifetime

- `KERR_INVALID` covers bad arguments, malformed requests and wrong owners.
  `KERR_EXISTS` includes a second open by this task. `KERR_NO_SPACE` includes
  exhausted ports, shared RAM or layout slots.
- `KERR_BUSY` means the call could not be queued or could not sleep.
  Retry later. An open first retries by itself for about a second while the
  GUI's queue is full (`gui_ask`), as LIBKIT does for a menu and for the theme
  as a window opens. For a busy present the same back image stays writable.
  A busy close leaves local resources intact.
- `KERR_NOT_FOUND` covers a missing GUI, a stale window and an observed
  close. After any successful open, call gui_close even if the service
  disappears. A close error other than busy still releases local resources
  for an open window.
- A GUI close leaves the client task running so it can wind down. A task
  exit closes its mailbox and releases its references. The GUI checks for
  missing or replaced mailboxes once per second and removes orphan panes.
  A task slot alone cannot identify a window after task ID reuse.
- Open, present and close are synchronous and can wait for the next session
  turn. An unresponsive GUI can stall the caller. The GUI polls up to one
  inbox depth per frame and continues serving requests while the screen
  is on loan. Its input posts never wait on a client.

## Class registry

The object server holds the class registry, for programs with or without a desktop
([objects-v1](objects-v1.md)). The desktop keeps a copy of its list as a [watcher](objects-v1.md#protocol) whose
events come to `gui.v1`. It only posts to the server and never waits for it.

- It asks for the list at start, when a new server appears and when the list has changed. It looks once a
  second, also while a full-screen program has the screen. `desktop` in the Run box, unless it is
  `desktop mkdir`, posts a rescan. One that finds no server, or a full port, is posted once it can be.
- One request is open at a time. The desktop closes its range when the list comes, when the server's port has
  gone or after 5 seconds without an answer, and asks again after the last two.
- It takes a list only for its open request and with a generation above 0 and at most 64 classes. It ends
  every string itself. Each new list logs `GUI classes COUNT generation N` on console 1.
- The bar shows the list's problem. After 5 seconds without a server, or without a list from the server
  there is, it shows `Object server not running` when the server's port is missing and `Object server not
  answering` when it is there, one of them once until the next list, and only if `/SYS/BOOT.CFG` has a
  `SERVICE=` line. Any of these waits while another message shows, the Run box is open or a full-screen program has
  the screen.
- The desktop starts and works without the server, and keeps its last list when the server ends.

Types 19 to 21 of this protocol were its requests while the desktop held it.
They were never released, so the numbers are free. Type 16, an earlier request for a fixed list of class
names, is retired. All four reply `KERR_INVALID`. The desktop's own object classes do not come from the list yet.

## Protocol

The client and server share [protocol.h](../../system/libgui/protocol.h).
The GUI owns `gui.v1`. Each pixel client owns `gui.input.NN`, with its two-digit
decimal task ID. The port handle changes on every creation. A client calls
the service with a reply token. Replies carry a signed status in `type`. Successful console
open, clipboard get, clipboard list, theme get, status get and surface stock also return data. One-way requests
have no effect, except the object server's [events](objects-v1.md#protocol). Input travels in the
other direction as a one-way post with the event word in `type`.

| Type | Request payload in native 32-bit words |
| --- | --- |
| 1, open | Event port, fresh shared handle, width, height, then 32 bytes of zero-terminated title |
| 2, present | `KSharedRange` with the handle, exact back image offset and image byte count |
| 3, close | Pixel window handle |
| 4, console open | Fresh shared handle for the launch record |
| 5, console focus | Launch handle |
| 6, console close | Launch handle |
| 7, clipboard set | Fresh handle, count, four pairs of type and byte size |
| 8, clipboard get | Type |
| 9, clipboard list | Empty |
| 10, clipboard clear | Empty |
| 11, present rectangle | Same `KSharedRange` as type 2 followed by one or two signed x, y, width, height tuples |
| 12, theme get | Empty |
| 13, open resizable | Event port, fresh shared handle, then 16-bit width, height, least width and least height, then the 32-byte title |
| 14, replace images | Current handle, fresh shared handle or 0, width, height |
| 15, menu set | Current handle, then a `KSharedRange` holding the count and the menu records |
| 16, retired | None: the reply is `KERR_INVALID` |
| 17, draw | Current handle, writable image offset, `KSharedRange` of the list in the command allocation, flags |
| 18, status get | Empty |
| 22, surface load | Current handle, kind, `KSharedRange` of the pixels, width, height |
| 23, surface free | Current handle, surface |
| 24, surface stock | Which stock surface |
| 25, open without images | As type 13 |

Types 19 to 21 are unused, and the reply to them is `KERR_INVALID`. They were kept for the class registry, which the
[object server](objects-v1.md) now has on a port of its own.

A task holds a shared range once, however often it maps it, so the GUI refuses
a range that it already holds for something else: a window's images or command
allocation, the clipboard item, or the range it has sent the
[object server](objects-v1.md) to fill. A console's launch record is refused
too. The reply is `KERR_INVALID`, or `KERR_EXISTS` when an open request names a
window's range or a launch record, and draw has its own rule for a buffer that
another window bound. The requests of `desktop.v1` follow the same rule.

Clipboard set uses the first count pairs. Data starts at offset zero and
follows directory order without alignment gaps. The handle must be dedicated
to this item. Get returns a `KSharedRange` for that type. List returns only
the active type and size pairs, with the count implied by the reply size.

A console launch record contains two zero-terminated fields, a 128-byte path
and 256-byte argument array. The GUI snapshots and releases the mapping
before loading the program. On success it replies with four words giving
the console ID, task ID, launch handle and service port. The client clears
the launch record before retaining it. With NULL output it releases the
page immediately. No event port is needed. Further control requires the
original sender ID and a still-live launch handle. The kernel never reuses
that handle during the boot. The GUI holds no reference between requests,
so the launcher releasing its last reference ends control. As with pixel
buffers, programs must keep these handles private to the protocol.

For a pixel window the client creates one zeroed shared allocation. Word zero is the GUI's
closed flag. Image A starts at byte 4, image B at byte `4 + width * height`.
The GUI starts displaying A. The client starts writing B. The handle
identifies the window and may only be used for that window. The GUI checks
the sender, mailbox incarnation and expected back image for both kinds of present.
As elsewhere on this machine, these checks rely on cooperative tasks.

Open resizable (type 13, `GuiOpenKit`) packs its four sizes into 16-bit
fields so that the request keeps the 32-byte title within a message's 48
bytes. Its reply and checks match type 1's, plus the size limits above.
Replace images (type 14, `GuiImages`) names the window by its current
handle, which must belong to a resizable window of the sender's live
mailbox, or the reply is `KERR_NOT_FOUND` for no such window and
`KERR_INVALID` for another task's window or a fixed one. The new handle
must hold two images of the stated size and must not already be a window,
launch record or clipboard item. A size outside 4 to 1024 (a multiple of 4)
by 1 to 736 is `KERR_INVALID`. On success the GUI releases its mapping of
the old range and shows image A of the new one in full. For a window without
images (type 25) a new handle of 0 gives it the stated size and no images, and a
range of images ends that state, along with the binding of its command allocation. For
any other window 0 is `KERR_INVALID`. The resize event
word is type 11, `AEVUM_EVENT_SURFACE` in `aevum.h`, unlike the
[console resize event](kernel-v6.md#console-events) of type 8, which
counts cells.

Open without images (type 25, a `GuiOpenKit`) has the checks and reply of type
13. Its handle names one range of exactly 20,480 bytes (`GUI_DRAWABLE_BYTES`),
kept for the window's life: word zero is the closed flag and the command
allocation starts at byte 4096 (`GUI_DRAWABLE_LIST`). A draw request then names
that handle for both the window and the list, whose offset counts from the
range's start, and gives `page` 0. Presents are `KERR_INVALID`. The GUI posts no
`GUI_EVENT_EXPOSE` for the image it makes before the first list since the open
or a resize, as the program is about to send that.

Draw (type 17, `GuiDraw`) runs a list of drawing commands, the format in
[drawlist.h](../../system/drawlist/drawlist.h), into the window's image. The
request names the window by its current handle and gives `page`, the byte
offset of the client's writable image, the same value present rectangle
passes; `PIXELS` and `KEYED` read from that image. The list lies in the
window's command allocation, which `gui_draw` makes on first use: one shared
range of exactly 16384 bytes (`GUI_DRAW_BYTES`), kept through resizes and
freed by `gui_close`. The first list binds its handle to the window, and every
later list must use the same one. The GUI refuses, with `KERR_INVALID`, a
handle that is a window, launch record or clipboard item, a range that does
not lie within the 16384 bytes, a size that is not a multiple of 4, a page
that is not the writable image, another task's window and a malformed list.
A closed window is `KERR_NOT_FOUND`. A first list whose handle another window
has already bound, because another task named it first, or whose allocation
the GUI cannot map at the time, is `KERR_BUSY`: the GUI binds nothing, and the
client keeps the step and sends it again later. A handle bound by another
window stays refused until that window closes. The client can still write the range, so
the GUI first copies the list into its own memory, then checks and runs only
the copy. It runs the list before it replies, so the client may reuse the
range at once. `GUI_DRAW_CONTINUES` (bit 0 of the flags) marks every list of a
step but the last: the GUI runs each at once but shows the window's changes
only after the last. While such a step is open on the GPU path the shown frame,
DESKTOP or tiled, composes nothing, for at most 250 ms once per step, and not while the
window is minimised; after that the GUI shows the step as far as it has run,
and each later list of the step as it comes, so a client that never sends the
last list, or sends its lists slowly, cannot stop the desktop. A STYLE command's `k` word is the style number (0 to 15) and, in bit 8
(`DL_STYLE_SMOOTH`, 0x100), a font bit: text in that style is drawn from the
smooth 8 x 16 font, where the classic style uses the bitmap font. Every other bit
of `k` must be zero. A GUI that does not know the bit refuses the list as
malformed with `KERR_INVALID`, and the client then paints pixels. A style keeps
its font until the next STYLE for that number. Where the GUI draws a list on the GPU, a smooth glyph
shows its coverage on 5 levels: bg, three blends 1/4, 2/4 and 3/4 of the way from bg to fg, and fg.
The blends are palette entries 16 to 30, which V2 GUI2 reserves for five (fg, bg) pairs at a time.
A pair keeps its entries while any open window may still show it, until that window is drawn again
whole from the GUI's copy. A style whose pair finds no free entries, a style whose fg or bg is itself
16 to 30, and the software path draw fg where the coverage is 8 or more and bg elsewhere. A theme
change rewrites the blends' colours.
A GUI that knows type 17 accepts lists for every window
for the window's whole life, whatever its frame or display path, and never
refuses a well-formed one later. Only a GUI without type 17 refuses it, with
`KERR_INVALID` to the first list, after which the client presents pixels for
the window's life. On V2, while the window's frame is shown, DESKTOP or tiled,
and the display is not lent, the GUI records the list into the window's video
memory image as part of its next frame and stops keeping its own copy current
(ADR 0069). A [window without images](#windows-without-images) has no copy and no software
path: its first list makes its image, and a list that cannot run on the GPU is dropped
and the window exposed. Any other window in a tiled frame gets that image at the first frame after
its first list, and again after each resize, so the list before it takes the
software path, which runs the list in software into the GUI's copy of the
window and uploads the changed area as a present rectangle does. A list that
comes while such an area is still owed has the copy put into a second image
first, or into the window's own when there is no video memory for a second. A list for a
window whose frame is not shown, or any list while the display is lent, is
checked and then dropped: it changes nothing on the screen and nothing in the
GUI's copy. So is a list that comes while the GUI is opening the display again
after a loan. Such a window gets `GUI_EVENT_EXPOSE` when its frame is shown
again, or when the display comes back after the loan. A list for a window whose
image the loan lost is skipped too, until the frame that makes the image again,
which posts the event. When the GUI loses or
replaces the image of a window that has sent a draw list, after a full-screen
program borrowed the display, a frame that failed with lists in it, a new image
after a resize, or a list or present that the GUI had to run in its stale copy,
it also posts the event word `GUI_EVENT_EXPOSE` (0x0F000000) to the window. A
client that draws with lists must redraw the whole window on every expose. The
event can come at any time, and more than once. A full event queue
does not lose it: the GUI posts it again each turn until it is delivered. While a full-screen
program has the display the GUI posts none and keeps it for the return. Until then it keeps the
window's lists off the GPU path (running them in its stale copy) until then.

Status get (type 18, `GUI_STATUS_GET`) needs no window. Its reply is a
`GuiStatus`, three 32-bit words: the frame rate, then the screen's width and
height in pixels. The frame rate is the number of frames in which the GUI
composed and showed a change during the last whole second it measured,
rounded to frames a second. It is 0 on a quiet desktop and while a
full-screen program has the screen, whose own frames it does not count. A
client that draws the rate causes frames itself: the About window's clock
alone makes one a second, and opening the window makes a few. The GUI counts
its frames whether or not anyone asks, and works the rate out only for a
request. A request with a payload gets `KERR_INVALID`, and so does any
request from a GUI without type 18. A later GUI may add words to the reply,
so a client takes a longer one and reads the words it knows.

Surface load (type 22, `GuiSurfaceLoad`), surface free (type 23, `GuiSurfaceFree`) and surface stock
(type 24) are described under [Surfaces](#surfaces). The commands of a draw list are under
[Draw commands](#draw-commands).

A full swap copies only the small control message. The GUI
still transfers visible pixels from main RAM to the display using its
existing raster path, updating both buffered display pages. There is no
per-window pixel console, device lease or graphics call in the client.

### Draw commands

A list is a row of commands, each a header word, the command in its low 16 bits and its length in words,
header included, in the high 16, then its operands, one word each. A CLIP of the whole window holds until
the list's first `CLIP`. Every command draws inside the clip and the window only.

| Command | Operands | Draws |
| --- | --- | --- |
| 1, `CLIP` | x y w h | Nothing: limits the commands after it |
| 2, `FILL` | x y w h index | A solid rectangle |
| 3, `STYLE` | k fg bg | Nothing: sets text style k |
| 4, `TEXT` | x y count, then characters and styles | 8 x 16 glyphs in one row |
| 5, `COPY` | sx sy w h dx dy | A rectangle of the window itself, elsewhere |
| 6, `PIXELS` | x y w h | A rectangle of the client's writable image |
| 7, `KEYED` | x y w h key | The same, except pixels equal to key |
| 8, `LINE` | x0 y0 x1 y1 index | A line one pixel wide, with both its ends |
| 9, `FRAME` | x y w h index | A rectangle's outline, one pixel wide |
| 10, `ELLIPSE` | x y w h index | The outline of the ellipse that fills the rectangle |
| 11, `DISC` | x y w h index | That ellipse, filled |
| 12, `TRIANGLE` | x0 y0 x1 y1 x2 y2 index | A filled triangle, its edges included |
| 13, `SURFACE` | id sx sy w h dx dy key | A rectangle of surface id, except pixels equal to key, or all of them when key is `0xFFFFFFFF` |

The points of `LINE` and `TRIANGLE` and the corner of `FRAME`, `ELLIPSE` and `DISC` lie within -32768 to
32767, and those three have sides of 0 to 2047. A list that breaks this is malformed. A shape with a side of 0 draws nothing.

The shapes are exact, so that a list gives the same pixels on the GPU and in software. A line takes the
steps of the [V2 line command](libdraw-v1.md): with `major` the longer of its two distances, step i of 0
to `major` lies `(i * distance + (major - n) / 2) / major` along each axis, rounded down, where n is 1 on
an axis the line runs backwards along and otherwise 0. A clip cuts pixels off it and never shifts it. A
triangle's row runs from the leftmost to the rightmost pixel of its three edges, each drawn as a `LINE`.
An ellipse's row r, counted from the nearer end, has `v = 2r + 1 - h` and starts at column
`(w - w * isqrt((h * h - v * v) * 1024) / (32 * h)) / 2`, at most `(w - 1) / 2`, and its middle rows are
w wide. Its outline is the pixels of each row that the next row outwards does not cover, and at least one
at each side.

### Surfaces

A surface is an image the GUI holds and can draw from. A program loads it once and then names it by its
handle: `SURFACE` copies any part of it into the window. The program keeps no pixels of its own, and
nothing crosses from it to the GUI when it draws. The one kind so far is the pixmap
(`GUI_KIND_PIXMAP`, 1): palette indices that do not change once loaded. To change one, free it and load
another.

Surface load names the window by its current handle and gives a shared range of exactly `height` rows,
each `width` bytes filled up to a multiple of 4, from offset 0. Sides are 1 to 1024. The GUI copies the
pixels before it replies and lets go of the range, so the client then frees both, and a loaded surface
holds none of the kernel's shared blocks. The reply is the handle, above 0. Another kind, a bad size, a
range of another length or the handle of a window, launch record or clipboard item is `KERR_INVALID`. A
window may hold 8 surfaces with at most 1 MiB of rows between them, and the GUI 30 in all: past either,
or without memory, the reply is `KERR_NO_SPACE`. An unknown window is `KERR_NOT_FOUND`, and another
task's is `KERR_INVALID`.

A surface belongs to the window that loaded it. Only that window's lists can draw it, and a `SURFACE`
that names anything else draws nothing, without an error. It lasts until surface free, or until the
window closes, however that comes about: by the client, by the user or because the program ended or
trapped. No handle is used again soon after it is freed. A freed surface that a list has already drawn stays drawn.

The GUI keeps each surface in main RAM. On V2 it also puts one into video memory when a list first draws
it, and again after a full-screen program has had the display. When a window's picture finds no room there,
the programs' surfaces leave video memory before any picture does, and the log says `GUI surfaces dropped N`.
A surface that has no room is drawn from RAM. That is slower and looks the same.

Surface stock (type 24) gives a surface that every window may draw and none can free. Its reply is five
words: the handle, width, height, the index to leave out (key) and a count. There are two.
`GUI_STOCK_ICONS` (0) has the [toolbar icons](#theme-roles-and-toolbar-icons): 32 pixels wide and 16 high for
each icon, with icon i at (0, 16 i) and, at (16, 16 i), the same icon disabled: every second pixel, in
the theme's dark role. A theme change redraws the disabled ones, and the handle stays. The GUI reads the
atlas at the first request. Without one the reply is `KERR_NOT_FOUND`. `GUI_STOCK_OBJECTS` (1) has the
desktop's eight object pictures side by side, 56 pixels wide and 48 high each, in the order of
`DESKTOP_ICON_NAMES` in [desktop_protocol.h](../../system/gui/desktop_protocol.h). Any other number is
`KERR_INVALID`. A GUI without types 22 to 24 answers them with `KERR_INVALID`.

### Theme roles and toolbar icons

Theme get (type 12) needs no window. Its reply is 36 bytes: 16 role bytes, the
theme's 32-bit stamp, then 16 console colour bytes. A client that reads only the
first 20 bytes sees the earlier reply, and LIBKIT treats a 20-byte reply as one
without the console colours (`has_text` false). The console colour byte `i` is
the palette index, in the same ranges as a role byte, that the theme's `textmap`
gives text attribute colour `i` (0 to 15), so a terminal can draw any
attribute with the desktop's own colours. Each role byte is the palette index that a LIBKIT
role draws with, in `KIT_ROLE_*` order: ink, face, light, dark, bar, chip,
pane, pane_ink, select, select_ink, status, status_ink, error, go, stop and
accent. An index is 0 to 15, a theme colour, or 64 to 95, a workstation colour
(`system/gui/workstation.py`). The stamp starts at 1 and grows by one at each
theme switch. A request with a payload gets `KERR_INVALID`.

After each successful `theme NAME`, the GUI posts the theme-changed event word
`0x0C000000` (`AEVUM_EVENT_THEME`, type 12 with no payload) once to the event
port of every pixel window, once the new theme is current. A window whose
port is full misses it. A client that redraws on this event reloads the roles
with theme get, and can compare stamps to notice a switch it missed. LIBKIT's
`kit_theme_load` sends the request and decodes the reply into `struct KitTheme`,
and LIBKIT's window host compares the stamp at each 250 ms timer tick, so a
missed event still reloads the theme. The host sends each of those requests
once: with the GUI's queue full it goes on and asks at the next tick.

A theme file gives the roles as `role.NAME=INDEX` lines, NAME being a role in
lower case as listed above. A role the file omits follows the frame roles:
ink, light, dark, select_ink and status_ink take `bar_text`; face, bar, chip,
select and status take `bar`; pane takes `body`; pane_ink takes text attribute
7's `textmap` entry; error, go, stop and accent take `accent`. An unknown role
or an index outside the two ranges makes the line invalid, so the whole file
falls back to the built-in Workstation theme as for any bad line. Workstation
uses only 0 and 15. Friendly maps the faces, bevels and bars onto the
workstation colours and keeps panes and the error marker in its own.

Every desktop image holds the toolbar icon atlas `/SYS/ICONS/TOOLBAR.ICN`,
built by `system/libkit/icons.py`. It is a 32-bit little-endian icon count,
then 256 bytes per icon: 16 rows of 16 palette indices, top row first. Index
0 is transparent. The icons use the workstation colours. They are numbered by
`KIT_ICON_*`: new 0, open 1, save 2, cut 3, copy 4, paste 5, undo 6, find 7,
build 8, run 9, split 10, folder 11, file 12, arrows up 13, down 14, left 15
and right 16, gear 17, close 18, tree open 19, tree shut 20 and trash 21.
`kit_theme_load` asks for the stock [surface](#surfaces) of them on its first call with a window, and LIBKIT
then records an icon as one `SURFACE`. Only a program that draws an icon into pixels, or whose desktop has
no stock surface, reads the atlas itself.

## Verification

Run `make test-gui-v2-surface`, part of `make test-gui`, for the [surface test](../../tests/integration/gui/surface.py).
Lines, shapes and a pixmap drawn by the GPU must equal the picture the probe's own list executor makes, also
after the pixmap is freed and loaded again within a step, after a full-screen program and after a theme change.
Bad loads must be refused, programs that end or trap must leave no surface behind, and one that gives up its
video memory to large windows must still be drawn. `make test-drawlist` checks the shapes' geometry on the host.

Run `make test-gui-drag` for the [motion benchmarks](../../tests/gui/drag.py)
and [pixel comparisons](../../tests/gui/damage.py). The latter compare
incremental placement with full redraws and exercise Escape, both themes,
overlapping windows, hidden producers and unaligned partial updates.

Run `make test-pixel` to exercise [custom formats](../../tests/integration/gui/clipboard.c),
invalid offers, replacement and release, then [drive PIXEL](../../tests/integration/gui/pixel.py)
on both devices. The test checks the actual raster and shell contents across task exits.

`make test-libkit-build` builds and uses a LIBKIT program on the machine.
Run `make test-libkit` for the [LIBKIT probe](../../tests/integration/gui/kit_probe.c), which loads
Friendly's roles and the toolbar icons as a desktop client and must receive the theme-changed
event when `theme WORK` is given. The [theme test](../../tests/integration/gui/themes.sh) in
`make test-gui` checks theme get's roles under both themes on both graphics devices.

Run `make test-gui-v2-menus`, part of `make test-gui`, for the [menu bar test](../../tests/integration/gui/menus.py).
Its [probe](../../tests/integration/gui/menu_probe.c) first sends malformed trees that must be refused,
then the test reads the bar's text from the raster, chooses items by click and by Alt with a letter, and
checks that a stale tree, a disabled item and Alt's letter send nothing, and that a shell shows the
Desktop menu. F10 and the Desktop menu's `Run...` must open the Run box, which completes a name with
Tab, recalls the history with Up and Down, runs a command and a program and closes, and closes on Escape without the probe seeing the typing; `not found` must show in
the bar, and MAIN's pane must reach the screen's last row. On DESKTOP the taskbar must show its switch
and the probe's button on that row in FRIENDLY and in WORK, the button's light must turn from mint to
amber as the probe minimises, a click on it must restore the probe, and a zoomed probe must stop above
the taskbar. It also makes each class that the [object server](objects-v1.md) lists as an application's own,
the System corner's window list, which marks and restores a minimised window in FRIENDLY and in WORK, a frame shown from the Desktop menu,
its New Frame and Close Pane items, that Alt with a letter no title uses reaches the window, that an Alt
release lost under a full-screen program leaves no Alt held, that the bar has no Logo button, and the
System corner's theme choice. The probe also opens a text pane, the window without menus, and checks that
status get refuses a payload.

Run `make test-gui-v2-about`, part of `make test-gui`, for the [About window test](../../tests/integration/gui/about.py).
It opens the window from the System corner and reads its rows from the raster: the release `ver` prints, and
figures that are plausible and follow a file copy, the pointer's motion and the clock. A second choice must
raise the one window, also when it is minimised and from MAIN's Run box, and OK, Return, Escape and the close
box must each close it. A missing `/BIN/ABOUT` and a full desktop must each give their message, a desktop
object must keep to the one window, a shell in `/HOME` on a second disk must still get the system disk's
figure, and the window must open with no toolbar atlas.

Run `make test-gui-v2-classes`, part of `make test-gui`, for the desktop's [copy of the class
list](../../tests/integration/gui/classes.py): the lists it logs and the bar's messages at start, after a
rescan and after the server ends, the five seconds before it is called missing, a server with no place free,
a full or closed server port, an image whose service is missing, one that names none, and a probe that serves
false lists. It also checks that types 16 and 19 to 21 are refused.

Run `make test-gui-v2-window-limit`, part of `make test-gui`, for the
[window limit test](../../tests/integration/gui/window_limit.py). It opens twelve windows, reads and clicks each
one's taskbar button, and must be refused the thirteenth. With large windows it must be refused one while all of
them show, with no picture taken for it, open it once one is minimised, and see the minimised one drawn again as it
was when restored. A window that shows and loses its picture must have a plain body, with the pointer and the front
window still live, and come back as it was once another closes. The
[window room test](../../tests/integration/gui/window_room.py), `make test-gui-v2-window-room` in `make test-slow`,
goes on while short: a small window under the one that
goes without must keep its picture, the windows must be as they were after MAIN, after a full-screen program and
after one grew and shrank, and
one uncovered in a drag must be drawn before the release.
With the kernel's ports used up by consoles and a program that holds the rest, MUSIC, Pixel and
About must each be reported in place of the message the bar shows.

Run `make test-gui-v2-window-loan`, part of `make test-gui`, for the
[window loan test](../../tests/integration/gui/window_loan.py). A full-screen program takes the display while one
window is covered whole and another minimised, and both must have what they had when they show again. So must a tile
of MAIN, with the program run from the tile beside it and from DESKTOP.

Run `make test-gui-v2-drawable`, part of `make test-gui`, for the
[test of windows without images](../../tests/integration/gui/drawable.py). Its
[probe](../../tests/integration/gui/drawable_client.c) sends what such a window must be refused. What its lists
draw, with text in both fonts, must equal the picture it makes itself and presents once it has asked for images, in
two sizes. A resized window must be plain where its first list draws nothing, and ask for no second one. The picture
must be back after a full-screen program, and programs that end or fault must leave no range behind. LIBKIT's windows
are such windows, so the window limit, room and loan tests, whose windows are TERM's, cover shortages.

Run `make test-gui-v2-kit-tall`, part of `make test-gui`, for the [tall window test](../../tests/integration/gui/kit_tall.py):
the [LIBGUI probe](../../tests/integration/gui/client.c) opens 1024 × 736 images on the V2 DESKTOP and must be told
a 1024 × 720 body at once, and with a 736 least body it must be told nothing and the sizing control must not take
its window over the taskbar.

Run `make test-libgui` for both graphics devices. The [guest probe](../../tests/integration/gui/client.c)
checks page rotation, request validation, ownership, close and reopen.
The [integration test](../../tests/integration/gui/client.py) launches
[Swatches](../../examples/gui/swatches.c) from the GUI shell and checks
composed RGB, input, console IDs, user close and task death. It opens a shell,
resizes it during an edit, quits the launcher and completes the command. For a manual
run, start `make run-gui`, then enter `run /DEMO/SWATCHES` in the floating shell.
Hover over a tile or press Space to rotate the colours. Press T to open a
shell, click Swatches and press Q to quit. The shell remains available.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
