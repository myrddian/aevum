# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Drive the global menu bar on the compact V2 desktop with the menu probe (menu_probe.c): the bar
shows the focused window's tree, a click or Alt and a letter opens a menu, a choice reaches the probe,
a stale or disabled item sends nothing, and a window without menus shows the Desktop menu. F10 and the
Desktop menu's Run... open the Run box, which completes with Tab, walks the history with Up and Down,
runs a program and closes, or closes on Escape, and a message such as not found shows in the bar.
MAIN's panes reach the foot of the screen, which has no bottom rows, while DESKTOP keeps its taskbar on
the last row: its buttons restore a minimised window and show its light, and a zoomed window stops
above it. It also asks the class registry, follows the Desktop menu's frame list, New Frame and Close
Pane, checks that a lost Alt release under a full-screen program leaves no Alt behind, and uses the
System Settings corner that replaced the Logo button, whose window items list the taskbar's windows
too, in FRIENDLY and, beside the frame bar, in WORK."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from compact_bench import CLOCK, DOWN, IMAGE, UP, guest, motion, pixels, send, settle  # noqa: E402

BUILD = Path("build")
FONT = (BUILD / "font8x16.bin").read_bytes()


# Glyph rows 1 to 14: the top row of a drop-down holds its bevel and the bottom row of the bar the
# underline of a title's Alt letter.
TOP, BOTTOM = 1, 15


def bold(rows):
    return bytes(r | (r >> 1) for r in rows)


GLYPHS = {}
for code in range(32, 127):
    GLYPHS[FONT[16 * code + TOP:16 * code + BOTTOM]] = chr(code)
    GLYPHS.setdefault(bold(FONT[16 * code + TOP:16 * code + BOTTOM]), chr(code))

ALT, KEY_F, KEY_D, KEY_X = 226, 9, 7, 27
ENTER, ESCAPE, DOWN_KEY, F9, F10 = 40, 41, 81, 66, 67
TAB, UP_KEY = 43, 82
SHELL = 4


def key(code, pressed):
    return 0x01000000 | (0x10000 if pressed else 0) | code


def tap(code):
    return [key(code, True), key(code, False)]


def char(c):
    return 0x07000000 | ord(c)


def text(m, col, row, length):
    """The glyphs at cells col to col + length - 1 of row, plain or bold, ? for anything else."""
    out = ""
    for i in range(length):
        data = pixels(m, 8 * (col + i), 16 * row, 8, 16)
        paper = max(set(data), key=data.count)
        rows = bytes(sum((p != paper) << (7 - j) for j, p in enumerate(data[r:r + 8]))
                     for r in range(8 * TOP, 8 * BOTTOM, 8))
        out += GLYPHS.get(rows, "?")
    return out


def lines(m):
    return [line for line in m.tool("console_cells", id=SHELL)["lines"] if line]


def wait_for(m, needle, steps=60):
    for _ in range(steps):
        settle(m, 1)
        if any(needle in line for line in lines(m)):
            return
    raise AssertionError((needle, lines(m), m.console()[-6:]))


def act(m, *events):
    send(m, *events)
    settle(m, 1)


def click(m, x, y):
    act(m, motion(x, y), DOWN, UP)


def park(m):
    """Moves the pointer off the bar and the drop-downs, so that it covers no text read."""
    act(m, motion(900, 600))


def open_menu(m, x):
    click(m, x, 8)
    park(m)


def menus(m):
    return [line for line in lines(m) if line.startswith("MENU")]


# The bar from column 1: Probe in bold, then a blank and the label of each title.
FILE_X, EDIT_X = 8 * 8, 13 * 8
NEW_Y, SAVE_Y, LOCKED_Y = 24, 40, 40


def bar_shows_menus(m):
    assert text(m, 1, 0, 15) == "Probe File Edit", text(m, 1, 0, 15)
    title = pixels(m, 56, 0, 40, 16)
    assert len(set(title)) >= 2, "File title has no ink"


def click_choose(m):
    before = len(menus(m))
    open_menu(m, FILE_X)
    assert text(m, 7, 1, 4) == "New ", text(m, 7, 1, 4)
    assert text(m, 7, 2, 4) == "Save", text(m, 7, 2, 4)
    click(m, FILE_X, SAVE_Y)
    wait_for(m, "MENU 2")
    assert len(menus(m)) == before + 1, menus(m)


def alt_mnemonic(m):
    act(m, key(ALT, True), key(KEY_F, True), char("f"), key(KEY_F, False), key(ALT, False))
    assert text(m, 7, 1, 3) == "New", text(m, 7, 1, 3)
    act(m, *tap(DOWN_KEY), *tap(ENTER), char("\r"))
    wait_for(m, "MENU 1")
    assert not any(line in ("CHAR 102", "CHAR 70", "CHAR 13") for line in lines(m)), lines(m)


def stale_tree(m):
    before = menus(m)
    open_menu(m, FILE_X)
    assert text(m, 7, 2, 4) == "Save"
    m.tool("console_send", id=SHELL, text="n")
    wait_for(m, "TREE 2 0")
    click(m, FILE_X, SAVE_Y)
    settle(m, 2)
    assert menus(m) == before, menus(m)
    # The new tree is live: Revert now sits where Save was.
    open_menu(m, FILE_X)
    assert text(m, 7, 2, 6) == "Revert", text(m, 7, 2, 6)
    click(m, FILE_X, SAVE_Y)
    wait_for(m, "MENU 7")


def disabled_item(m):
    before = menus(m)
    open_menu(m, EDIT_X)
    click(m, EDIT_X, LOCKED_Y)
    settle(m, 2)
    assert menus(m) == before, menus(m)
    act(m, *tap(ESCAPE))
    m.tool("console_send", id=SHELL, text="e")
    wait_for(m, "ENABLED")
    open_menu(m, EDIT_X)
    click(m, EDIT_X, LOCKED_Y)
    wait_for(m, "MENU 5")


def no_menu_pane(m):
    """The boot shell is a TERM window, whose own menus the bar shows. A window with no menus, the
    About pane (a text pane), shows the Desktop menu instead. The shell has the focus again after."""
    # The shell's title, left of where the probe's window opened.
    click(m, 200, 104)
    assert text(m, 1, 0, 4) == "Term", text(m, 1, 0, 12)
    about_open(m)
    assert text(m, 2, 0, 7) == "Desktop", text(m, 1, 0, 12)
    act(m, key(ALT, True), key(KEY_D, True), char("d"), key(KEY_D, False), key(ALT, False))
    assert text(m, 2, 2, 9) == "New Shell", text(m, 2, 2, 12)
    act(m, *tap(ESCAPE))
    assert text(m, 2, 2, 9) != "New Shell"
    command(m, "close")
    click(m, 200, 104)


def corner_row(m, label):
    """Opens the System corner and returns the row of its item label, which must be listed."""
    open_menu(m, GEAR_X)
    labels = [text(m, CARD + 1, row, 13).rstrip() for row in range(1, 12)]
    assert label in labels, (label, labels)
    return 1 + labels.index(label)


def corner_choose(m, label):
    """Chooses the System corner's item label: a theme, a window or About."""
    click(m, 8 * CARD + 24, 16 * corner_row(m, label) + 8)


def about_open(m):
    """Opens the About pane from the System corner: a text pane, which has no menus of its own."""
    corner_choose(m, "About CONS-32")
    settle(m, 2)


def f10_cmdline(m):
    act(m, *tap(F10), *[char(c) for c in "frame MAIN\n"])
    settle(m, 1)
    assert m.console()[-2:] == ["GUI frame MAIN", "GUI focus 0"], m.console()[-4:]
    act(m, *tap(F9))
    assert m.console()[-2:] == ["GUI frame DESKTOP", "GUI focus 2"], m.console()[-4:]
    settle(m, 1)
    assert text(m, 1, 0, 15) == "Probe File Edit", text(m, 1, 0, 15)


# The Run box: 64 cells wide from cell 32, rows 22 to 24, its title, the line and the message.
RUN_COL, RUN_ROW = 32, 22
# A message in the bar ends at cell 122, the cell before the one left clear of the gear.
NOTE_END = 123


def run_box_shown(m):
    return text(m, RUN_COL + 1, RUN_ROW, 3) == "Run"


def run_box(m):
    """F10 opens the Run box over the probe's window and the typing goes there, not to the probe; a
    click on the box keeps it open, and Escape closes it, taking the Escape character, and forgets
    the line."""
    before = lines(m)
    assert not run_box_shown(m)
    act(m, *tap(F10), *[char(c) for c in "abc"])
    assert run_box_shown(m), text(m, RUN_COL, RUN_ROW, 20)
    assert text(m, RUN_COL + 1, RUN_ROW + 1, 5) == "> abc", text(m, RUN_COL, RUN_ROW + 1, 20)
    # A click on the box keeps it open; Escape closes it.
    click(m, 8 * (RUN_COL + 20), 16 * (RUN_ROW + 1) + 8)
    assert run_box_shown(m) and text(m, RUN_COL + 1, RUN_ROW + 1, 5) == "> abc"
    act(m, *tap(ESCAPE), char("\x1b"))
    settle(m, 1)
    assert not run_box_shown(m), text(m, RUN_COL, RUN_ROW, 20)
    typed = [line for line in lines(m)[len(before):] if line.startswith(("CHAR", "KEY"))]
    assert "CHAR 97" not in typed and "CHAR 27" not in typed, typed
    act(m, *tap(F10))
    assert text(m, RUN_COL + 1, RUN_ROW + 1, 5) == ">    ", text(m, RUN_COL, RUN_ROW + 1, 20)
    act(m, *tap(ESCAPE), char("\x1b"))
    assert not run_box_shown(m)


def run_not_found(m):
    """A name that nothing has: the box closes and the bar shows the message before the gear."""
    note = "not found: nosuch"
    command(m, "nosuch")
    assert not run_box_shown(m)
    assert text(m, NOTE_END - len(note), 0, len(note)) == note, text(m, 90, 0, 33)
    # The next message replaces it.
    note = "not found: other"
    command(m, "other")
    assert text(m, NOTE_END - len(note), 0, len(note)) == note, text(m, 90, 0, 33)


def run_keys(m):
    """Tab completes a built-in's name in the box, and Up and Down walk the history, newest first."""
    act(m, *tap(F10), *[char(c) for c in "fram"], *tap(TAB))
    assert text(m, RUN_COL + 1, RUN_ROW + 1, 7) == "> frame", text(m, RUN_COL, RUN_ROW + 1, 20)
    act(m, *tap(ESCAPE), char("\x1b"))
    act(m, *tap(F10), *tap(UP_KEY))
    assert text(m, RUN_COL + 1, RUN_ROW + 1, 7) == "> other", text(m, RUN_COL, RUN_ROW + 1, 20)
    act(m, *tap(UP_KEY))
    assert text(m, RUN_COL + 1, RUN_ROW + 1, 8) == "> nosuch", text(m, RUN_COL, RUN_ROW + 1, 20)
    act(m, *tap(DOWN_KEY))
    assert text(m, RUN_COL + 1, RUN_ROW + 1, 7) == "> other", text(m, RUN_COL, RUN_ROW + 1, 20)
    act(m, *tap(ESCAPE), char("\x1b"))
    assert not run_box_shown(m)


def run_program(m):
    """A program run from the box opens its window on DESKTOP, which the System corner then lists,
    and the box closes."""
    command(m, "ls")
    settle(m, 2)
    assert not run_box_shown(m)
    corner_row(m, "LS")
    act(m, *tap(ESCAPE))
    command(m, "close")
    settle(m, 1)
    open_menu(m, GEAR_X)
    labels = [text(m, CARD + 1, row, 13).rstrip() for row in range(1, 12)]
    assert "LS" not in labels, labels
    act(m, *tap(ESCAPE))


def run_menu_item(m):
    """The Desktop menu's first item, Run..., with F10 as its key, opens the Run box. The About pane,
    which has no menus of its own, has the focus, so that the bar shows the Desktop menu."""
    about_open(m)
    desktop_menu(m)
    assert text(m, 2, 1, 6) == "Run...", text(m, 2, 1, 16)
    click(m, 40, 24)
    assert run_box_shown(m), text(m, RUN_COL, RUN_ROW, 20)
    act(m, *tap(ESCAPE), char("\x1b"))
    assert not run_box_shown(m)
    command(m, "close")


def panes_reach_foot(m):
    """No command line, mouse-documentation or who line: MAIN's tiled pane reaches the screen's last
    row, where DESKTOP's taskbar is not drawn, and the taskbar comes back with DESKTOP."""
    command(m, "frame MAIN")
    body = pixels(m, 900, 600, 8, 8)
    foot = pixels(m, 900, 760, 8, 8)
    assert body == foot, (body, foot)
    assert text(m, 1, TASK_ROW, 4) != "MAIN", text(m, 0, TASK_ROW, 20)
    act(m, *tap(F9))
    settle(m, 1)
    assert "GUI frame DESKTOP" in m.console()[-4:], m.console()[-4:]
    assert switch_shown(m), text(m, 0, TASK_ROW, 20)


# DESKTOP's taskbar on the screen's last row: MAIN from cell 1 and DESKTOP from cell 7, then a button
# a window from cell 16, every 18 cells, its label 3 cells in and its light 6 pixels in.
TASK_ROW, TASK_FIRST, TASK_WIDTH = 47, 16, 18
MINT, AMBER = 80, 84


def switch_shown(m):
    return text(m, 1, TASK_ROW, 4) == "MAIN" and text(m, 7, TASK_ROW, 7) == "DESKTOP"


def task_button(m, label):
    """The left pixel of the taskbar button whose label starts with label."""
    found = []
    for i in range(6):
        col = TASK_FIRST + TASK_WIDTH * i
        found.append(text(m, col + 3, TASK_ROW, len(label)))
        if found[-1] == label:
            return 8 * col
    raise AssertionError((label, found))


def task_light(m, x):
    return pixels(m, x + 6, 16 * TASK_ROW + 3, 14, 10)


def taskbar(m):
    """The taskbar's switch and the probe's button, whose light is mint while the probe is focused and
    amber once it is minimised; a click on the button restores it, focused, and another minimises it."""
    focus_probe(m)
    park(m)
    assert switch_shown(m), text(m, 0, TASK_ROW, 20)
    button = task_button(m, "Probe")
    assert MINT in task_light(m, button), task_light(m, button)
    x, y = probe_title(m)
    body = pixels(m, x - 100, y + 40, 16, 16)
    click(m, x - 60, y)
    park(m)
    assert pixels(m, x - 100, y + 40, 16, 16) != body, "the probe did not minimise"
    assert AMBER in task_light(m, button), task_light(m, button)
    click(m, button + 40, 16 * TASK_ROW + 8)
    park(m)
    assert pixels(m, x - 100, y + 40, 16, 16) == body, "the taskbar did not restore the probe"
    assert text(m, 1, 0, 15) == "Probe File Edit", text(m, 1, 0, 15)
    assert MINT in task_light(m, button), task_light(m, button)
    # A click on the focused window's button minimises it, and the next restores it.
    click(m, button + 40, 16 * TASK_ROW + 8)
    park(m)
    assert pixels(m, x - 100, y + 40, 16, 16) != body, "the focused window's button did not minimise it"
    assert AMBER in task_light(m, button), task_light(m, button)
    click(m, button + 40, 16 * TASK_ROW + 8)
    park(m)
    assert pixels(m, x - 100, y + 40, 16, 16) == body, "the taskbar did not restore the probe"
    # The MAIN button shows MAIN, and its frame bar has no taskbar; F9 comes back.
    click(m, 16, 16 * TASK_ROW + 8)
    assert "GUI frame MAIN" in m.console()[-4:], m.console()[-4:]
    park(m)
    assert not switch_shown(m), text(m, 0, TASK_ROW, 20)
    act(m, *tap(F9))
    settle(m, 1)
    assert switch_shown(m), text(m, 0, TASK_ROW, 20)


def task_row(m):
    """The taskbar's row of pixels, read 64 pixels at a time."""
    return b"".join(pixels(m, x, 16 * TASK_ROW, 64, 16) for x in range(0, 1024, 64))


def zoom_above_taskbar(m):
    """The probe's zoom box fills the desktop down to the row above the taskbar, which is still drawn;
    the restore box puts it back."""
    focus_probe(m)
    park(m)
    x, y = probe_title(m)
    bar = task_row(m)
    above = pixels(m, 400, 16 * TASK_ROW - 8, 8, 8)
    click(m, x - 36, y)
    park(m)
    settle(m, 1)
    assert pixels(m, 400, 16 * TASK_ROW - 8, 8, 8) != above, "the zoomed window stops short of the taskbar"
    assert task_row(m) == bar, "the zoomed window covers the taskbar"
    # The restore box, now at the right end of the zoomed title.
    click(m, 1024 - 36, 24)
    park(m)
    settle(m, 1)
    assert pixels(m, 400, 16 * TASK_ROW - 8, 8, 8) == above


def classes_query(m):
    m.tool("console_send", id=SHELL, text="c")
    wait_for(m, "CLASSES ")
    # Every name the registry gives is one kit_create makes, version 1, linked into the app.
    count = [int(line.split()[1]) for line in lines(m) if line.startswith("CLASSES ")][-1]
    found = [line.split() for line in lines(m) if line.startswith("CLASS ")]
    assert count > 0 and len(found) == count, (count, lines(m))
    assert all(f[2:] == ["1", "1", "PASS"] for f in found), found


def gui_log(m):
    return m.tool("console_cells", id=1)["lines"]


def command(m, line):
    act(m, *tap(F10), *[char(c) for c in line + "\n"])
    settle(m, 1)


def corner_windows(m):
    """The System corner lists DESKTOP's windows, the focused one checked. Choosing one focuses it,
    and shows it again once minimised, as the taskbar did."""
    focus_probe(m)
    row = corner_row(m, "Probe window")
    mark = pixels(m, 8 * CARD + 1, 16 * row + 2, 7, 12)
    assert len(set(mark)) == 2, "the focused window is not checked"
    act(m, *tap(ESCAPE))
    # The probe's minimise button, the third from its title's right end.
    x, y = probe_title(m)
    click(m, x - 60, y)
    assert text(m, 1, 0, 15) != "Probe File Edit", text(m, 1, 0, 15)
    # The minimised window is marked with a - in the same padding cell.
    row = corner_row(m, "Probe window")
    assert hidden_mark(m, row), "the minimised window is not marked -"
    click(m, 8 * CARD + 24, 16 * row + 8)
    park(m)
    assert text(m, 1, 0, 15) == "Probe File Edit", text(m, 1, 0, 15)
    assert len(set(pixels(m, x - 60, y - 4, 8, 8))) > 1, "the probe's title strip is not back"


def hidden_mark(m, row):
    """Whether the corner card's padding cell on row holds a -: ink on only one or two pixel rows,
    where a * covers more. The cell is read right of the card's left bevel."""
    cell = pixels(m, 8 * CARD + 1, 16 * row + 2, 7, 12)
    paper = max(set(cell), key=cell.count)
    inked = [r for r in range(12) if any(p != paper for p in cell[7 * r:7 * r + 7])]
    return 1 <= len(inked) <= 2


def probe_title(m):
    """The right end and middle row of the probe window's title strip: the probe's window opened
    second, at x 256 and y 144, 320 pixels wide, and has not moved."""
    return (256 + 320, 152)


# The Desktop menu's rows: Run..., New Shell, New Frame, Close Pane, Arrange Windows, then a Show
# item a frame.
NEW_FRAME_ROW, CLOSE_ROW, SHOW_ROW = 3, 4, 6


def desktop_menu(m):
    act(m, key(ALT, True), key(KEY_D, True), char("d"), key(KEY_D, False), key(ALT, False))


def consoles(m):
    return {c["id"] for c in m.tool("console_list")["consoles"]}


def closes(m):
    return len([line for line in m.console() if line.startswith("GUI close")])


def new_frame(m, name):
    """Chooses New Frame, which must make and show name, then goes back to DESKTOP. Returns the
    console of the new frame's shell."""
    before = consoles(m)
    desktop_menu(m)
    click(m, 40, 16 * NEW_FRAME_ROW + 8)
    assert "GUI frame %s" % name in m.console()[-6:], m.console()[-6:]
    # A new TERM creates its console after mapping its window.
    for _ in range(6):
        settle(m, 1)
        created = consoles(m) - before
        if created:
            break
    assert len(created) == 1, (name, created, m.console()[-6:])
    shell = max(created)
    act(m, *tap(F9))
    assert "GUI frame DESKTOP" in m.console()[-6:], m.console()[-6:]
    settle(m, 1)
    return shell


def desktop_items(m):
    """New Frame makes and shows FRAME2, then FRAME3 while FRAME2 exists, which the Desktop menu then
    lists after OTHER. Close Pane closes the focused About pane, a text pane, at once, and on a LIBKIT
    window whose client takes the close request it asks the client, as the close box does: the menu
    probe started with bare keeps its window. Its window closes when it quits."""
    click(m, 200, 104)
    about = consoles(m)
    about_open(m)
    about = consoles(m) - about
    assert len(about) == 1, about
    desktop_menu(m)
    labels = [text(m, 2, row, 15).rstrip() for row in range(1, 6)]
    assert labels == ["Run...", "New Shell", "New Frame", "Close Pane", "Arrange Windows"], labels
    act(m, *tap(ESCAPE))
    shell = new_frame(m, "FRAME2")
    new_frame(m, "FRAME3")
    # DESKTOP gives the focus back to the About pane, so the bar shows the Desktop menu again.
    desktop_menu(m)
    shows = [text(m, 2, SHOW_ROW + i, 11).rstrip() for i in range(4)]
    assert shows == ["Show MAIN", "Show OTHER", "Show FRAME2", "Show FRAME3"], shows
    click(m, 40, 16 * CLOSE_ROW + 8)
    settle(m, 1)
    assert not about & consoles(m), (about, consoles(m))
    # The bare probe, run from FRAME2's shell, opens a window on DESKTOP with no menus of its own.
    m.tool("console_send", id=shell, text="/BIN/TST/MENUPROBE bare\n")
    probe = [line for line in m.tool("console_cells", id=shell)["lines"] if line]
    for _ in range(60):
        settle(m, 1)
        probe = [line for line in m.tool("console_cells", id=shell)["lines"] if line]
        if "READY" in probe:
            break
    assert "READY" in probe, probe
    settle(m, 1)
    assert text(m, 2, 0, 7) == "Desktop", text(m, 1, 0, 12)
    before = closes(m)
    desktop_menu(m)
    click(m, 40, 16 * CLOSE_ROW + 8)
    settle(m, 1)
    probe = [line for line in m.tool("console_cells", id=shell)["lines"] if line]
    assert "CLOSE ASKED" in probe and closes(m) == before, (probe, m.console()[-4:])
    m.tool("console_send", id=shell, text="q")
    for _ in range(20):
        settle(m, 1)
        if closes(m) == before + 1:
            break
    assert closes(m) == before + 1, m.console()[-4:]
    click(m, 200, 104)


def frame_list(m):
    # A new frame's shell is a TERM in a tile, which logs its reserve, focus and window after the frame.
    before = consoles(m)
    command(m, "frame OTHER")
    assert "GUI frame OTHER" in m.console()[-6:], m.console()[-6:]
    # Finish attaching the tiled TERM before sending it the frame switch.
    for _ in range(6):
        settle(m, 1)
        created = consoles(m) - before
        if created and any("CONS-32 shell" in line for line in
                           m.tool("console_cells", id=max(created))["lines"]):
            break
    assert len(created) == 1, (created, m.console()[-6:])
    act(m, *tap(F9))
    assert "GUI frame DESKTOP" in m.console()[-3:], m.console()[-4:]
    settle(m, 1)
    # The About pane has no menus, so the bar shows the Desktop menu, which lists the frames. The
    # shell window is a TERM, whose own menus the bar would show. Focus it first, as before.
    click(m, 200, 104)
    about_open(m)
    desktop_menu(m)
    assert text(m, 2, SHOW_ROW, 9) == "Show MAIN", text(m, 1, SHOW_ROW, 16)
    assert text(m, 2, SHOW_ROW + 1, 10) == "Show OTHER", text(m, 1, SHOW_ROW + 1, 16)
    click(m, 40, 16 * (SHOW_ROW + 1) + 8)
    assert "GUI frame OTHER" in m.console()[-3:], m.console()[-4:]
    act(m, *tap(F9))
    assert "GUI frame DESKTOP" in m.console()[-3:], m.console()[-4:]
    settle(m, 1)
    command(m, "close")
    click(m, 200, 104)


def focus_probe(m):
    """Chooses the probe window in the System corner, so that it has the focus and its tree shows."""
    if text(m, 1, 0, 15) != "Probe File Edit":
        corner_choose(m, "Probe window")
        park(m)
    assert text(m, 1, 0, 15) == "Probe File Edit", text(m, 1, 0, 15)


def alt_passes(m):
    focus_probe(m)
    act(m, key(ALT, True), key(KEY_X, True), char("x"), key(KEY_X, False), key(ALT, False))
    wait_for(m, "CHAR 120")
    assert "KEY %d 1" % KEY_X in lines(m) and "KEY %d 0" % KEY_X in lines(m), lines(m)
    assert text(m, 7, 1, 3) != "New", "Alt+X opened a menu"


def other_shell(m):
    """The console of the shell that frame OTHER started, the newest one."""
    return max(c["id"] for c in m.tool("console_list")["consoles"])


def lent_wait(m, prefix):
    """Steps the machine, which settle cannot while a program has the screen at 640 x 480, until the
    GUI logs a line starting with prefix."""
    for _ in range(12):
        m.step(CLOCK)
        if any(line.startswith(prefix) for line in gui_log(m)):
            return
    raise AssertionError((prefix, gui_log(m)[-4:]))


def stuck_alt(m):
    send(m, key(ALT, True))
    m.step(CLOCK)
    m.tool("console_send", id=other_shell(m), text="run tunnel\n")
    lent_wait(m, "GUI lent ")
    # The GUI has lent the screen, so it never sees Alt go up.
    send(m, key(ALT, False))
    m.step(CLOCK)
    send(m, char("q"))
    lent_wait(m, "GUI returned ")
    settle(m, 2)
    focus_probe(m)
    before = lines(m).count("CHAR 102")
    act(m, key(KEY_F, True), char("f"), key(KEY_F, False))
    settle(m, 1)
    assert text(m, 7, 1, 3) != "New", "a plain letter opened a menu"
    assert lines(m).count("CHAR 102") == before + 1, lines(m)


def no_logo_button(m):
    assert "Logo" not in text(m, 100, 0, 28), text(m, 100, 0, 28)


# The gear takes cells 125 and 126 of the bar; its drop-down is right-aligned, 15 cells wide.
GEAR_X, CARD = 1004, 113


def gear_menu(m):
    gear = pixels(m, 1000, 0, 16, 16)
    blank = pixels(m, 900, 0, 16, 16)
    assert len(set(gear)) >= 2 and gear != blank, "no gear at the bar's right end"
    open_menu(m, GEAR_X)
    assert text(m, CARD + 1, 1, 8) == "FRIENDLY", text(m, CARD, 1, 15)
    assert text(m, CARD + 1, 2, 4) == "WORK", text(m, CARD, 2, 15)
    # The shown theme is checked: a * in the padding cell, which the card's left bevel edges, so
    # compare that cell right of the bevel with the unchecked item's.
    mark, plain = (pixels(m, 8 * CARD + 1, 16 * row + 2, 7, 12) for row in (1, 2))
    assert len(set(plain)) == 1 and len(set(mark)) == 2, (mark, plain)
    click(m, 8 * CARD + 24, 16 * 2 + 8)
    settle(m, 1)
    assert "GUI theme WORK" in gui_log(m), gui_log(m)[-4:]
    work_corner(m)
    command(m, "theme FRIENDLY")
    assert "GUI theme FRIENDLY" in gui_log(m)[-3:], gui_log(m)[-4:]


def work_corner(m):
    """WORK has no menu bar, but on V2 DESKTOP its frame bar ends with the gear too: its window list
    restores a minimised window. Its taskbar, in the theme's colours, has the switch and the probe."""
    gear = pixels(m, 1000, 0, 16, 16)
    assert len(set(gear)) >= 2 and gear != pixels(m, 900, 0, 16, 16), "no gear in WORK"
    park(m)
    assert switch_shown(m), text(m, 0, TASK_ROW, 20)
    task_button(m, "Probe window")
    x, y = probe_title(m)
    corner_choose(m, "Probe window")
    park(m)
    body = pixels(m, x - 100, y + 40, 16, 16)
    click(m, x - 60, y)
    park(m)
    assert pixels(m, x - 100, y + 40, 16, 16) != body, "the probe did not minimise"
    row = corner_row(m, "Probe window")
    assert hidden_mark(m, row), "the minimised window is not marked -"
    click(m, 8 * CARD + 24, 16 * row + 8)
    park(m)
    assert pixels(m, x - 100, y + 40, 16, 16) == body, "the corner did not restore the probe"


def about_pane(m):
    before = {c["id"] for c in m.tool("console_list")["consoles"]}
    corner_choose(m, "About CONS-32")
    settle(m, 2)
    new = [c["id"] for c in m.tool("console_list")["consoles"] if c["id"] not in before]
    assert len(new) == 1, new
    about = [line for line in m.tool("console_cells", id=new[0])["lines"] if line]
    assert len(about) == 1 and about[0].startswith("CONS-32 kernel 0."), about
    command(m, "close")


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "menus.img"
        shutil.copyfile(IMAGE, disk)
        subprocess.run([BUILD / "cons32-disk", disk, "put", BUILD / "menu-probe", "/BIN/TST/MENUPROBE"], check=True)
        with guest(BUILD, disk) as m:
            settle(m, 8)
            m.tool("console_send", id=SHELL, text="/BIN/TST/MENUPROBE\n")
            wait_for(m, "READY")
            wait_for(m, "TREE 1 0")
            refused = [line for line in lines(m) if line.startswith(("PASS", "FAIL"))]
            assert len(refused) == 11 and all(line.startswith("PASS") for line in refused), refused
            print("PASS invalid_trees")
            classes_query(m)
            print("PASS classes_query")
            settle(m, 2)
            for check in (bar_shows_menus, click_choose, alt_mnemonic, stale_tree, disabled_item):
                check(m)
                print("PASS", check.__name__)
            for check in (f10_cmdline, run_box, run_not_found, run_keys, run_program, run_menu_item, panes_reach_foot):
                check(m)
                print("PASS", check.__name__)
            no_menu_pane(m)
            print("PASS no_menu_pane")
            for check in (corner_windows, taskbar, zoom_above_taskbar, frame_list, alt_passes, stuck_alt, desktop_items, no_logo_button,
                          about_pane, gear_menu):
                check(m)
                print("PASS", check.__name__)
    print("V2 menu bar passed titles, clicks, Alt letters, stale trees, disabled items, the Run box from F10"
          " and Run..., Tab and history in it, Escape, a message in the bar, MAIN to the foot of the screen,"
          " DESKTOP's taskbar, its lights and restore, a zoom above it, the Desktop menu, the class registry, the window list in FRIENDLY and WORK, the frame list,"
          " New Frame, Close Pane, Alt under a loan and the System corner")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
