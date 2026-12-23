# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Windows that do not show while a full-screen program has the display, on V2. Its return loses every
window's picture, and one that does not show then gets another only when it shows. A window covered whole
and a minimised one must each come back with what they had, and so must the tiles of MAIN, both those shown
across the loan and those in a frame shown only later. There is video memory for all of them throughout."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from desk_shell import boot_shell  # noqa: E402
from lisp_demos import Machine  # noqa: E402
from compact_bench import IMAGE, pixels, send, settle  # noqa: E402
from menus import F9, command, gui_log, park, tap  # noqa: E402
from window_limit import large, tapped  # noqa: E402
from window_room import borrowed  # noqa: E402

BUILD = Path("build")
UNDER, FRONT = 1, 2  # the large windows' taskbar buttons, after the boot shell's
WINDOWS = 3


def shown(m):
    """What the windows show: the area the boot shell takes, inside its frame, which both others cover."""
    park(m)
    return b"".join(pixels(m, x, y, 64, 64) for y in range(112, 432, 64) for x in range(152, 664, 64))


def consoles(m):
    return {c["id"] for c in m.tool("console_list")["consoles"]}


def printed(m, console, line):
    m.tool("console_send", id=console, text=line + "\n")
    settle(m, 2)


def loan(m, console):
    printed(m, console, "/DEMO/AFTERGLOW")
    borrowed(m)
    settle(m, 6)


def both_minimised(m):
    """The large windows, the front one with the focus."""
    for i in (FRONT, UNDER):
        tapped(m, WINDOWS, i)
        settle(m, 2)


def desktop(m):
    """The boot shell is covered whole and the front window minimised when the window between them runs
    the program."""
    shell = boot_shell(m.tool, lambda: settle(m, 1))
    printed(m, shell, "help")
    ids = []
    for place in range(WINDOWS - 1):
        before = consoles(m)
        assert large(m, shell, place)
        ids += consoles(m) - before
    both_minimised(m)
    covered = shown(m)
    for i in (UNDER, FRONT):
        tapped(m, WINDOWS, i)
        settle(m, 1)
    printed(m, ids[1], "ps")
    minimised = shown(m)
    assert len({covered, minimised}) == 2 and len(set(covered)) > 1 and len(set(minimised)) > 1
    tapped(m, WINDOWS, FRONT)
    settle(m, 1)
    loan(m, ids[0])
    tapped(m, WINDOWS, FRONT)
    settle(m, 2)
    assert shown(m) == minimised, "the minimised window lost what it had"
    both_minimised(m)
    assert shown(m) == covered, "the covered window lost what it had"


def tiled(m):
    """MAIN's first tile while the second runs the program, and then while DESKTOP does."""
    shell = boot_shell(m.tool, lambda: settle(m, 1))
    send(m, *tap(F9))
    settle(m, 2)
    first = max(m.tool("console_list")["consoles"], key=lambda c: c["w"])["id"]
    before = consoles(m)
    command(m, "split")
    settle(m, 3)
    second = max(consoles(m) - before)
    printed(m, first, "help")
    tile = shown(m)
    assert len(set(tile)) > 1, "the first tile shows nothing"
    loan(m, second)
    assert shown(m) == tile, "the tile lost what it had"
    send(m, *tap(F9))
    settle(m, 2)
    loan(m, shell)
    send(m, *tap(F9))
    settle(m, 2)
    assert shown(m) == tile, "the tile of the frame not shown lost what it had"


def main():
    for check in (desktop, tiled):
        if len(sys.argv) > 1 and check.__name__ not in sys.argv[1:]:
            continue
        with Machine(BUILD / "aevum-mcp", BUILD / "kernel.c32n", Path(IMAGE), "--disk-volatile",
                     "--graphics", "v2") as m:
            settle(m, 8)
            check(m)
        print("PASS", check.__name__)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
