# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Drive CREATE on the V2 desktop through MCP: physical input, the window image as palette indices,
text read back through the 8 x 16 font, the global menu bar and the file dialog."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from menus import BOTTOM, GLYPHS, TOP  # noqa: E402

CLOCK = 16_000_000
DOWN, UP = 0x03010001, 0x03000001
SHELL = 4
ALT, CTRL, ENTER, ESCAPE, F5, RIGHT = 226, 224, 40, 41, 62, 79
KEY_S = 22

# CREATE opens at 1024 x 688 under the title row, at the top of the desktop under the bar.
BODY = (0, 32, 1024, 688)


def motion(x, y):
    # The board reports 640 x 480 absolute positions in all video modes.
    assert 0 <= x < 1024 and 0 <= y < 768, (x, y)
    return 0x02000000 | (((y * 479 + 383) // 767) << 10) | ((x * 639 + 511) // 1023)


def key(code, pressed=True):
    return 0x01000000 | (0x10000 if pressed else 0) | code


def tap(code):
    return [key(code), key(code, False)]


def chars(text):
    return [0x07000000 | ord(c) for c in text]


class Desk:
    def __init__(self, machine):
        self.m = machine

    def push(self, *events):
        for event in events:
            self.m.tool("input_push", word=event)

    def step(self, ticks=1):
        for _ in range(ticks):
            self.m.step(CLOCK)

    def boot(self):
        """Waits for the desktop and then for the prompt of the shell at SHELL, which loses a command
        typed before it. Its console may still be to come."""
        self.step(8)
        if not self.prompted():
            self.wait(self.prompted, "the boot shell's prompt")

    def prompted(self):
        made = any(c["id"] == SHELL for c in self.m.tool("console_list")["consoles"])
        return made and self.lines(SHELL)[-1:] == ["/>"]

    def act(self, *events, ticks=1):
        self.push(*events)
        self.step(ticks)

    def click(self, x, y, ticks=1):
        self.act(motion(x, y), DOWN, UP, ticks=ticks)

    def drag(self, start, end):
        """The desktop takes hold on one frame and follows the pointer on the next."""
        self.act(motion(*start), DOWN)
        self.act(motion(*end))
        self.act(UP, ticks=2)

    def tasks(self):
        return [t["name"] for t in self.m.tool("task_list")["tasks"]]

    def lines(self, console):
        return [line for line in self.m.tool("console_cells", id=console)["lines"] if line]

    def wait(self, predicate, what, ticks=40):
        for _ in range(ticks):
            self.step()
            if predicate():
                return
        raise AssertionError((what, self.lines(1)[-4:], self.lines(SHELL)[-4:]))

    def region(self, x, y, w, h):
        """The palette indices of a region, as a list of rows of bytes."""
        rows = [bytearray() for _ in range(h)]
        for tx in range(x, x + w, 64):
            for ty in range(y, y + h, 64):
                tw, th = min(64, x + w - tx), min(64, y + h - ty)
                got = self.m.tool("frame_read", layer="raster", x=tx, y=ty, w=tw, h=th)["rows"]
                for j, row in enumerate(got):
                    rows[ty - y + j] += bytes.fromhex(row)
        return rows

    def pixel(self, x, y):
        return self.region(x, y, 1, 1)[0][0]

    def rgb(self, x, y):
        return self.m.tool("frame_read", x=x, y=y, w=1, h=1)["rows"][0].lower()

    def find(self, text, x, y, w, h):
        """The first (x, y) within the region at which text is drawn, or None. The row above a glyph's
        rows 1 to 14 is the paper."""
        # A window at the foot of the screen leaves fewer rows below its last line than 16.
        rows = self.region(x, y, w + 8 * len(text), min(h + 16, 768 - y))
        for dy in range(min(h, len(rows) - BOTTOM + 1)):
            for dx in range(w):
                if all(glyphs(rows, dx + 8 * i, dy, 1) == c for i, c in enumerate(text)):
                    return (x + dx, y + dy)
        return None

    def menu(self, title_col, item_row):
        """Chooses an item of the global bar: the title whose label starts at title_col, then the
        item on item_row of its drop-down."""
        self.click(8 * title_col + 4, 8)
        self.click(8 * title_col + 8, 16 * item_row + 8, ticks=2)


def glyphs(rows, x, y, count):
    out = ""
    for i in range(count):
        paper = rows[y][x + 8 * i]
        bits = bytes(sum((rows[y + r][x + 8 * i + j] != paper) << (7 - j) for j in range(8))
                     for r in range(TOP, BOTTOM))
        out += GLYPHS.get(bits, "?")
    return out


def bar_text(desk, col, count):
    return glyphs(desk.region(8 * col, 0, 8 * count, 16), 0, 0, count)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
