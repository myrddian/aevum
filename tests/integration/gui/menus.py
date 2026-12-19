# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Drive the global menu bar on the compact V2 desktop with the menu probe (menu_probe.c): the bar
shows the focused window's tree, a click or Alt and a letter opens a menu, a choice reaches the probe,
a stale or disabled item sends nothing, F10 keeps the command line and a window without menus shows
the Desktop menu. It also asks the class registry, follows the taskbar's MAIN and DESKTOP switch and
the Desktop menu's frame list, New Frame and Close Pane, checks that a lost Alt release under a
full-screen program leaves no Alt behind, and uses the System Settings corner that replaced the Logo button."""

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
    assert text(m, 2, 1, 9) == "New Shell", text(m, 2, 1, 12)
    act(m, *tap(ESCAPE))
    assert text(m, 2, 1, 9) != "New Shell"
    command(m, "close")
    click(m, 200, 104)


def about_open(m):
    """Opens the About pane from the System corner: a text pane, which has no menus of its own."""
    open_menu(m, GEAR_X)
    click(m, 8 * CARD + 24, 16 * 4 + 8)
    settle(m, 2)


def f10_cmdline(m):
    act(m, *tap(F10), *[char(c) for c in "frame MAIN\n"])
    settle(m, 1)
    assert m.console()[-2:] == ["GUI frame MAIN", "GUI focus 0"], m.console()[-4:]
    act(m, *tap(F9))
    assert m.console()[-2:] == ["GUI frame DESKTOP", "GUI focus 2"], m.console()[-4:]
    settle(m, 1)
    assert text(m, 1, 0, 15) == "Probe File Edit", text(m, 1, 0, 15)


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


# The taskbar on row 46: the MAIN and DESKTOP switch, then a button for each window.
TASK_ROW = 46


def taskbar_switch(m):
    assert text(m, 1, TASK_ROW, 4) == "MAIN", text(m, 0, TASK_ROW, 16)
    assert text(m, 7, TASK_ROW, 7) == "DESKTOP", text(m, 0, TASK_ROW, 16)
    click(m, 24, 16 * TASK_ROW + 8)
    assert m.console()[-2] == "GUI frame MAIN", m.console()[-4:]
    act(m, *tap(F9))
    assert m.console()[-2] == "GUI frame DESKTOP", m.console()[-4:]
    settle(m, 1)
    # DESKTOP is already shown: its button changes nothing.
    log = m.console()
    click(m, 80, 16 * TASK_ROW + 8)
    assert m.console() == log, m.console()[-4:]


# The Desktop menu's rows: New Shell, New Frame, Close Pane, Arrange Windows, then a Show item a
# frame.
NEW_FRAME_ROW, CLOSE_ROW, SHOW_ROW = 2, 3, 5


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
    settle(m, 1)
    shell = max(consoles(m) - before)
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
    labels = [text(m, 2, row, 15).rstrip() for row in range(1, 5)]
    assert labels == ["New Shell", "New Frame", "Close Pane", "Arrange Windows"], labels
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
    command(m, "frame OTHER")
    assert "GUI frame OTHER" in m.console()[-6:], m.console()[-6:]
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
    """Clicks the probe window's taskbar button, the second, so that it has the focus and its tree
    shows. A click on the focused window's button would minimise it."""
    if text(m, 1, 0, 15) != "Probe File Edit":
        click(m, 300, 16 * TASK_ROW + 8)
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
    command(m, "theme FRIENDLY")
    assert "GUI theme FRIENDLY" in gui_log(m)[-3:], gui_log(m)[-4:]


def about_pane(m):
    before = {c["id"] for c in m.tool("console_list")["consoles"]}
    open_menu(m, GEAR_X)
    assert text(m, CARD + 1, 4, 13) == "About CONS-32", text(m, CARD, 4, 15)
    click(m, 8 * CARD + 24, 16 * 4 + 8)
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
            f10_cmdline(m)
            print("PASS f10_cmdline")
            no_menu_pane(m)
            print("PASS no_menu_pane")
            for check in (taskbar_switch, frame_list, desktop_items, alt_passes, stuck_alt, no_logo_button, about_pane,
                          gear_menu):
                check(m)
                print("PASS", check.__name__)
    print("V2 menu bar passed titles, clicks, Alt letters, stale trees, disabled items, F10, the Desktop"
          " menu, the class registry, the taskbar switch, the frame list, New Frame, Close Pane, Alt under"
          " a loan and the System corner")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
