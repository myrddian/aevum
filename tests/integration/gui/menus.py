# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Drive the global menu bar on the compact V2 desktop with the menu probe (menu_probe.c): the bar
shows the focused window's tree, a click or Alt and a letter opens a menu, a choice reaches the probe,
a stale or disabled item sends nothing, F10 keeps the command line and a window without menus shows
the Desktop menu."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from compact_bench import DOWN, UP, guest, motion, pixels, send, settle  # noqa: E402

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

ALT, KEY_F, KEY_D = 226, 9, 7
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
    # The shell's title, left of where the probe's window opened.
    click(m, 200, 104)
    assert text(m, 2, 0, 7) == "Desktop", text(m, 1, 0, 12)
    act(m, key(ALT, True), key(KEY_D, True), char("d"), key(KEY_D, False), key(ALT, False))
    assert text(m, 2, 1, 9) == "New Shell", text(m, 2, 1, 12)
    act(m, *tap(ESCAPE))
    assert text(m, 2, 1, 9) != "New Shell"


def f10_cmdline(m):
    act(m, *tap(F10), *[char(c) for c in "frame MAIN\n"])
    settle(m, 1)
    assert m.console()[-2:] == ["GUI frame MAIN", "GUI focus 0"], m.console()[-4:]
    act(m, *tap(F9))
    assert m.console()[-2:] == ["GUI frame DESKTOP", "GUI focus 2"], m.console()[-4:]
    settle(m, 1)
    assert text(m, 1, 0, 15) == "Probe File Edit", text(m, 1, 0, 15)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "menus.img"
        shutil.copyfile(BUILD / "default.img", disk)
        subprocess.run([BUILD / "cons32-disk", disk, "put", BUILD / "menu-probe", "/BIN/TST/MENUPROBE"], check=True)
        with guest(BUILD, disk) as m:
            settle(m, 8)
            m.tool("console_send", id=SHELL, text="/BIN/TST/MENUPROBE\n")
            wait_for(m, "READY")
            wait_for(m, "TREE 1 0")
            refused = [line for line in lines(m) if line.startswith(("PASS", "FAIL"))]
            assert len(refused) == 10 and all(line.startswith("PASS") for line in refused), refused
            print("PASS invalid_trees")
            settle(m, 2)
            for check in (bar_shows_menus, click_choose, alt_mnemonic, stale_tree, disabled_item):
                check(m)
                print("PASS", check.__name__)
            f10_cmdline(m)
            print("PASS f10_cmdline")
            no_menu_pane(m)
            print("PASS no_menu_pane")
    print("V2 menu bar passed titles, clicks, Alt letters, stale trees, disabled items, F10 and the Desktop menu")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
