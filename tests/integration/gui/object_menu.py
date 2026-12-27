# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""The menu that a right press on a desktop object opens (system/gui/object_menu.HC, popup.HC) on the compact
V2 desktop, read back from the raster. Its items have an icon each and those of a broken object are off. The
pointer and the keys choose, and Escape, a press outside, another object, a theme and a new scan of the desktop
close it. It stays on the screen and above the taskbar, lies over the windows, and leaves the desktop as it was."""

import shutil
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from desk_shell import boot_shell  # noqa: E402
from lisp_demos import Machine  # noqa: E402
from compact_bench import DOWN, IMAGE, UP, motion, pixels, settle  # noqa: E402
from menus import DOWN_KEY, ENTER, ESCAPE, UP_KEY, act, char, click, command, gui_log, park, tap  # noqa: E402
from window_room import borrowed  # noqa: E402
from props import DESK, KINDS, escape, kinds_disk, label, running  # noqa: E402
from props_window import Screen, menu_at, props  # noqa: E402

BUILD = Path("build")
RIGHT_DOWN, RIGHT_UP = 0x03010003, 0x03000003
ALL = ["Open", "Make Shadow", "Lisp Listener", "Properties..."]
SHELL_ICON, PIXEL, MUSIC, LOGO = 0, 2, 3, 6


def place(i):
    return 60, 68 + 80 * i


def right(m, i):
    act(m, motion(*place(i)), RIGHT_DOWN, RIGHT_UP)


def menu(m, i, count=4):
    return menu_at(m, *place(i), count)


def screen(m):
    """All of the desktop but the top bar, whose clock runs, and the taskbar."""
    return Screen(m, 64, 704).rows


def items_and_look(m):
    park(m)
    before = screen(m)
    right(m, PIXEL)
    found = menu(m, PIXEL)
    assert found.items() == ALL, found.items()
    icons = list(found.icons.values())
    assert len(set(icons)) == 4 and all(len(set(icon)) > 2 for icon in icons), "an item has no icon"
    # The highlight follows the pointer, and changes only its item.
    x, y = found.at["Make Shadow"]
    plain = pixels(m, x + 30, y - 10, 8, 20)
    other = pixels(m, x + 30, found.at["Lisp Listener"][1] - 10, 8, 20)
    act(m, motion(x, y))
    assert pixels(m, x + 30, y - 10, 8, 20) != plain
    assert pixels(m, x + 30, found.at["Lisp Listener"][1] - 10, 8, 20) == other
    escape(m)
    park(m)
    assert screen(m) == before, "the menu left something behind"


def closing(m):
    """Each way to close it does nothing else."""
    park(m)
    before, log = screen(m), gui_log(m)
    for how, events in (("Escape", [*tap(ESCAPE), char("\x1b")]),
                        ("a press on the desktop", [motion(900, 500), DOWN, UP]),
                        ("a press on an icon", [motion(*place(LOGO)), DOWN, UP]),
                        ("a right press on the desktop", [motion(900, 500), RIGHT_DOWN, RIGHT_UP])):
        right(m, PIXEL)
        assert menu(m, PIXEL).items() == ALL, how
        act(m, *events)
        settle(m, 1)
        park(m)
        assert screen(m) == before and gui_log(m) == log, (how, gui_log(m)[-3:])
    # A right press on another object opens that one's menu.
    right(m, PIXEL)
    right(m, LOGO)
    assert menu(m, LOGO).items() == ALL and menu(m, PIXEL).items() != ALL
    command(m, "desktop")
    assert menu(m, LOGO).items() != ALL
    for theme in ("WORK", "FRIENDLY"):
        right(m, PIXEL)
        command(m, f"theme {theme}")
        assert menu(m, PIXEL).items() != ALL, theme
        right(m, PIXEL)
        assert menu(m, PIXEL).items() == ALL, theme
        escape(m)


def choosing(m):
    right(m, PIXEL)
    act(m, *tap(DOWN_KEY), *tap(DOWN_KEY), *tap(ENTER), char("\r"))
    settle(m, 1)
    assert label(m, 7) == "Pixel", "Down, Down and Return did not make a shadow"
    right(m, PIXEL)
    act(m, *tap(UP_KEY), *tap(ENTER), char("\r"))
    settle(m, 2)
    window = props(m)
    assert window and window.name == "Pixel", gui_log(m)[-4:]
    escape(m)
    right(m, MUSIC)
    found = menu(m, MUSIC)
    click(m, *found.at["Open"])
    settle(m, 3)
    assert running(m, "MUSIC") == 1, m.tool("task_list")


def edges(m):
    """Low on the screen it moves up, above the taskbar; over a window it lies in front."""
    click(m, *place(SHELL_ICON))
    settle(m, 2)
    right(m, LOGO)
    act(m, *tap(DOWN_KEY), *tap(DOWN_KEY), *tap(ENTER), char("\r"))
    settle(m, 1)
    right(m, 7)
    found = menu(m, 7)
    assert found.items() == ALL and found.y + 112 <= 752, (found.items(), found.y)
    escape(m)
    act(m, motion(100, 232), RIGHT_DOWN, RIGHT_UP)
    found = menu_at(m, 100, 232)
    assert found.items() == ALL and found.x + 176 > 200, found.items()
    escape(m)


def broken(m):
    """Open and Make Shadow are off, and choosing one does nothing."""
    right(m, 1)
    good = menu(m, 1).icons
    escape(m)
    right(m, 2)
    found = menu(m, 2)
    assert found.items() == ALL
    assert found.icons["Open"] != good["Open"] and found.icons["Properties..."] == good["Properties..."]
    count = len([line for line in gui_log(m) if line])
    click(m, *found.at["Make Shadow"])
    settle(m, 1)
    assert not label(m, 6) and len([line for line in gui_log(m) if line]) == count, gui_log(m)[-3:]
    escape(m)
    right(m, 2)
    click(m, *menu(m, 2).at["Properties..."])
    settle(m, 2)
    assert props(m).tray.endswith(KINDS[1][3][-16:]), vars(props(m))
    escape(m)


def full_screen(m):
    """A program that takes the display while the menu is open, and gives it back."""
    console = boot_shell(m.tool, lambda: settle(m, 1))
    m.tool("console_send", id=console, text="/DEMO/AFTERGLOW\n")
    right(m, PIXEL)
    borrowed(m)
    settle(m, 6)
    escape(m)
    right(m, PIXEL)
    assert menu(m, PIXEL).items() == ALL, gui_log(m)[-4:]


def folder(m):
    """Inside a folder there is one more item, which puts a shadow on the desktop."""
    command(m, "desktop mkdir Box")
    command(m, "desktop")
    act(m, motion(*place(PIXEL)), DOWN, motion(*place(7)), UP)
    settle(m, 1)
    assert label(m, 0) == "Pixel", label(m, 0)
    right(m, 0)
    found = menu(m, 0, 5)
    assert found.items() == ALL[:2] + ["Pin to Desktop"] + ALL[2:], found.items()
    click(m, *found.at["Pin to Desktop"])
    settle(m, 1)
    command(m, "desktop link1")
    settle(m, 2)
    assert props(m).facts["File"] == DESK + "LINK1.OBJ", vars(props(m))


def main():
    with tempfile.TemporaryDirectory() as tmp:
        for check in (items_and_look, closing, choosing, edges, full_screen, folder, broken):
            disk = Path(tmp) / "menu.img"
            shutil.copyfile(IMAGE, disk)
            if check == broken:
                kinds_disk(disk)
            with Machine(BUILD / "aevum-mcp", BUILD / "kernel.c32n", disk, "--disk-volatile",
                         "--graphics", "v2") as m:
                settle(m, 8)
                check(m)
            print("PASS", check.__name__)
    print("V2 object menu passed its look, every way to choose and to close it, the screen's edges, a folder,"
          " a full-screen program and a broken object")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
