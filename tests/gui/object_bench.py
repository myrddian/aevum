# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""What a desktop object's menu and Properties window cost on the V2 desktop: the time from the right press to
the finished menu, from one item's highlight to the next, from Properties... to the finished window, and from
a click on a picture to its change, and the RAM in use. A measurement, not a test.
With --press it times the right press alone, which also works on a tree without the menu.

A time is the cycles from pushing the input to the last change on the screen, in STEP cycle steps."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration" / "gui"))

from desk_shell import boot_shell  # noqa: E402
from lisp_demos import Machine  # noqa: E402
from compact_bench import CLOCK, DOWN, IMAGE, UP, motion, send, settle  # noqa: E402
from create_screen import Desk  # noqa: E402
from menus import ESCAPE, char, park, tap  # noqa: E402

BUILD = Path("build")
STEP = 50_000
CARD = (0, 208, 1024, 208)  # the old card's rows and the menu's
WINDOW = (256, 144, 456, 384)
RIGHT = [0x03010003, 0x03000003]
PIXEL = (60, 228)
RUNS = 3


def quiet(m, area, seconds):
    """Steps that long: the cycles to the last change of area."""
    desk = Desk(m)
    last, seen = 0, hash(tuple(bytes(row) for row in desk.region(*area)))
    for n in range(1, int(seconds * CLOCK) // STEP + 1):
        m.step(STEP)
        now = hash(tuple(bytes(row) for row in desk.region(*area)))
        last = n if now != seen else last
        seen = now
    return last * STEP


def timed(m, area, seconds, *events):
    send(m, *events)
    return quiet(m, area, seconds)


def show(name, values):
    print(f"{name}: {sum(values) // len(values):,} cycles, of {len(values)} from {min(values):,} to {max(values):,}",
          flush=True)


def used(m, console):
    m.tool("console_send", id=console, text="mem\n")
    settle(m, 2)
    lines = [line for line in m.tool("console_cells", id=console)["lines"] if line.startswith("Page pool")]
    return int(lines[-1].split()[2])


def escape(m):
    send(m, *tap(ESCAPE), char("\x1b"))
    settle(m, 1)


def press(m):
    send(m, motion(*PIXEL))
    settle(m, 1)
    return timed(m, CARD, 0.4, *RIGHT)


def window(m, console):
    from props_window import menu_at, props

    before = used(m, console)
    moves, opens = [], []
    for _ in range(RUNS):
        press(m)
        menu = menu_at(m, *PIXEL)
        send(m, motion(*menu.at["Open"]))
        settle(m, 1)
        moves.append(timed(m, CARD, 0.3, motion(*menu.at["Make Shadow"])))
        send(m, motion(*menu.at["Properties..."]))
        settle(m, 1)
        opens.append(timed(m, WINDOW, 1, DOWN, UP))
        shown = props(m)
        escape(m)
    show("next item highlighted", moves)
    show("Properties window opened", opens)
    press(m)
    send(m, motion(*menu.at["Properties..."]), DOWN, UP)
    settle(m, 2)
    picks = []
    for i in (3, 4, 5):
        send(m, motion(*shown.picture(i)))
        settle(m, 1)
        picks.append(timed(m, WINDOW, 0.5, DOWN, UP))
    show("picture chosen", picks)
    park(m)
    print(f"RAM in use: {before:,} KiB, with the window {used(m, console):,} KiB")


def main():
    with Machine(BUILD / "aevum-mcp", BUILD / "kernel.c32n", Path(IMAGE), "--disk-volatile",
                 "--graphics", "v2") as m:
        settle(m, 9)
        console = boot_shell(m.tool, lambda: settle(m, 1))
        presses = []
        for _ in range(RUNS):
            presses.append(press(m))
            escape(m)
        show("right press to the menu", presses)
        if "--press" not in sys.argv:
            window(m, console)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
