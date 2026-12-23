# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""What an input event costs CREATE on the V2 desktop: hovering the toolbar, a wheel notch in the code, a
press in the project tree and on the map, and the map and the tiles drawn again whole. A measurement, not a test.

Latency is the cycles from pushing the event to the region showing what it leads to, in 250K-cycle steps:
each case first runs its events and settles to learn that image, undoes them, then pushes them again,
three times. Work is the cycles in which a task other than idle ran, sampled every 100K cycles over the
30M cycles after the events, less the same window with no event. The pointer's own move shows at once,
so a hover's latency is the pointer's; its work is the toolbar's."""

import shutil
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration" / "gui"))

from lisp_demos import Machine  # noqa: E402
from create_screen import BODY, DOWN, UP, Desk, motion  # noqa: E402
from create_code import VIEW_Y, cell, park  # noqa: E402
from create_views import TILE_PITCH, TILE_ROW, VIEW, Map, tile_at, tree_open  # noqa: E402
import create  # noqa: E402

STEP, SAMPLE, WINDOW = 250_000, 100_000, 300
WHEEL_DOWN, WHEEL_UP = 0x03010007, 0x03010006
RIGHT_DOWN, RIGHT_UP = 0x03010003, 0x03000003
X, Y = BODY[0], BODY[1]


def latency(desk, region, events, undo):
    desk.act(*events, ticks=20)
    after = desk.region(*region)
    desk.act(*undo, ticks=20)
    assert desk.region(*region) != after, "the undo left the region as the events made it"
    desk.push(*events)
    for n in range(1, 400):
        desk.m.step(STEP)
        if desk.region(*region) == after:
            desk.step(2)  # past the double-click window before the next run
            return n * STEP
    raise AssertionError("the region never showed what the events lead to")


def busy(desk, events):
    desk.push(*events)
    n = 0
    for _ in range(WINDOW):
        desk.m.step(SAMPLE)
        n += desk.m.tool("task_list")["current"] != 0
    return n * SAMPLE


def measure(desk, name, region, events, undo, runs=3):
    late = sum(latency(desk, region, events, undo) for _ in range(runs)) // runs
    desk.act(*undo, ticks=20)
    work = busy(desk, events) - busy(desk, [])
    desk.act(*undo, ticks=20)
    print(f"{name}: latency {late:,} cycles, work {work:,} cycles")


def wheel(word):
    return [word, word & ~0x10000]


def cases(desk):
    bar = (X, Y, 200, 28)
    code_view = (X + 500, VIEW_Y + 100)
    measure(desk, "toolbar hover", bar, [motion(X + 14, Y + 14)], [motion(X + 600, VIEW_Y + 128)])
    measure(desk, "toolbar hover to the next button", bar, [motion(X + 38, Y + 14)], [motion(X + 14, Y + 14)])
    park(desk)
    measure(desk, "code wheel notch", (*cell(1, 1), 320, 48), [motion(*code_view), *wheel(WHEEL_DOWN)],
            wheel(WHEEL_UP))
    park(desk)
    tree = (X, Y + 28, 190, 16 * 11)
    a, b = desk.find("Map", *tree[:2], 120, tree[3]), desk.find("Tiles", *tree[:2], 120, tree[3])
    measure(desk, "tree selection", tree, [motion(a[0] + 4, a[1] + 8), DOWN, UP],
            [motion(b[0] + 4, b[1] + 8), DOWN, UP])
    park(desk)
    desk.menu(VIEW, 1)
    desk.step(20)
    m = Map(desk)
    m.swatch(1)
    desk.step(10)
    x, y = m.at(4, 2)
    box = (x - m.cell // 2, y - m.cell // 2, m.cell, m.cell)
    measure(desk, "map press", box, [motion(x, y), DOWN, UP], [motion(x, y), RIGHT_DOWN, RIGHT_UP])
    # A brush picked redraws the whole window, the map or the tiles with it.
    px, py = m.palette
    p, q = [motion(px + 30 * i + 14, py + 14) for i in (2, 1)]
    measure(desk, "map redrawn whole", (px, py, 120, 46), [p, DOWN, UP], [q, DOWN, UP])
    desk.menu(VIEW, 1)
    desk.step(20)
    tree_open(desk, "Tiles")
    desk.step(10)
    px, py = tile_at(0)
    p, q = [motion(px + TILE_PITCH * i + 18, py + 18) for i in (2, 1)]
    measure(desk, "tiles redrawn", (px, py, TILE_PITCH * 4, TILE_ROW), [p, DOWN, UP], [q, DOWN, UP])


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "create.img"
        shutil.copyfile(create.IMAGE, disk)
        with Machine("build/aevum-mcp", "build/kernel.c32n", disk, "--graphics", "v2") as machine:
            desk = Desk(machine)
            desk.step(8)
            create.launch(desk, "create test")
            park(desk)
            desk.step(4)
            cases(desk)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
