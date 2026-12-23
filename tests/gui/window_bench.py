# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""What a large LIBKIT window costs on the V2 desktop: the RAM in use with none, with TERM open at
800 x 640 and with CREATE open as well, the time to open that TERM, and the time to zoom it to the whole
desktop and back. A measurement, not a test.

A time is the cycles from pushing the input to the last change on the screen, in STEP cycle steps. Opening
includes loading the program. The pointer rests outside what is watched."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration" / "gui"))

from desk_shell import boot_shell  # noqa: E402
from lisp_demos import Machine  # noqa: E402
from compact_bench import CLOCK, DOWN, IMAGE, UP, motion, send, settle  # noqa: E402
from create_screen import Desk  # noqa: E402
from menus import park  # noqa: E402

BUILD = Path("build")
STEP = 250_000
W, H = 800, 640
WATCHED = (0, 64, 1024, 640)  # the windows' area without the bar's clock or the taskbar
ZOOM, RESTORE = (224 + W - 36, 72), (1024 - 36, 24)
RUNS = 3


def used(m, console):
    m.tool("console_send", id=console, text="mem\n")
    settle(m, 2)
    lines = [line for line in m.tool("console_cells", id=console)["lines"] if line.startswith("Page pool")]
    return int(lines[-1].split()[2])


def quiet(m, seconds):
    """Steps that long: the cycles to the last change of what is watched."""
    desk = Desk(m)
    last, seen = 0, None
    for n in range(1, int(seconds * CLOCK) // STEP + 1):
        m.step(STEP)
        now = hash(tuple(bytes(row) for row in desk.region(*WATCHED)))
        last = n if now != seen else last
        seen = now
    return last * STEP


def click(m, at):
    send(m, motion(*at))
    settle(m, 1)
    send(m, DOWN, UP)
    return quiet(m, 1.5)


def main():
    with Machine(BUILD / "aevum-mcp", BUILD / "kernel.c32n", Path(IMAGE), "--disk-volatile",
                 "--graphics", "v2") as m:
        settle(m, 9)
        console = boot_shell(m.tool, lambda: settle(m, 1))
        park(m)
        none = used(m, console)
        m.tool("console_send", id=console, text=f"/BIN/TERM --size {W}x{H} &\n")
        opened = quiet(m, 3)
        print(f"TERM opened at {W} x {H}: {opened:,} cycles")
        zooms = [(click(m, ZOOM), click(m, RESTORE)) for _ in range(RUNS)]
        print(f"zoomed: {sum(z for z, _ in zooms) // RUNS:,} cycles")
        print(f"restored: {sum(r for _, r in zooms) // RUNS:,} cycles")
        term = used(m, console)
        m.tool("console_send", id=console, text="/BIN/CREATE &\n")
        settle(m, 8)
        print(f"RAM in use: {none:,} KiB, with TERM {term:,} KiB, with CREATE too {used(m, console):,} KiB")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
