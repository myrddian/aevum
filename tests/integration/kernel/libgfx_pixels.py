# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Run the LIBGFX probe (libgfx/probe.c) and compare each picture it shows with one drawn here.

Usage: libgfx_pixels.py MCP KERNEL IMAGE [PROBE...]. IMAGE holds the probe as /BIN/TST/GFXPROBE.
"""

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from lisp_demos import Machine  # noqa: E402

FONT = Path("build/font8x16.bin").read_bytes()
MAX = 64  # frame_read's limit on each side


class Page:
    """The expected colours of a part of the raster, by position."""

    def __init__(self):
        self.pixels = {}

    def fill(self, x, y, w, h, color):
        for row in range(y, y + h):
            for col in range(x, x + w):
                self.pixels[col, row] = color

    def row(self, x, y, colors):
        for col, color in enumerate(colors, x):
            self.pixels[col, y] = color

    def text(self, x, y, string, ink, paper=None, left=0):
        """8 x 16 cells from x, without the columns before left. No paper leaves clear pixels."""
        for index, char in enumerate(string):
            for row in range(16):
                bits = FONT[ord(char) * 16 + row]
                for bit in range(8):
                    color = ink if bits & (128 >> bit) else paper
                    if color is not None and x + index * 8 + bit >= left:
                        self.pixels[x + index * 8 + bit, y + row] = color

    def compare(self, machine, name):
        blocks = {(x // MAX, y // MAX) for x, y in self.pixels}
        for column, line in sorted(blocks):
            rows = machine.tool("frame_read", layer="raster", x=column * MAX, y=line * MAX,
                                w=MAX, h=MAX)["rows"]
            shown = [bytes.fromhex(row) for row in rows]
            for (x, y), color in self.pixels.items():
                if (x // MAX, y // MAX) == (column, line) and shown[y % MAX][x % MAX] != color:
                    raise RuntimeError(f"{name}: pixel {x}, {y} is {shown[y % MAX][x % MAX]}, not {color}")


def fills(page):
    page.fill(0, 0, 14, 14, 0)
    for x, y in ((3, 1), (3, 2), (1, 3), (2, 3), (3, 3)):
        page.pixels[x, y] = 43
    page.fill(6, 4, 1, 4, 12)
    page.fill(5, 9, 3, 1, 10)
    page.pixels[1, 2] = 11
    page.pixels[2, 1] = 25


def lines(page):
    ends = ((5, 2), (2, 5), (-2, 5), (-5, 2), (-5, -2), (-2, -5), (2, -5), (5, -2))
    middle = ((3, 1), (1, 3), (-1, 3), (-3, 1), (-3, -1), (-1, -3), (1, -3), (3, -1))
    for i in range(8):
        for dx, dy in (ends[i], middle[i]):
            page.pixels[20 + 14 * i + dx, 30 + dy] = 41 + i
    page.row(0, 3, [49] * 36 + [0])


def overlap(page):
    page.row(0, 60, [*range(5), *range(72), 77, 78, 79])


def keyed(page):
    page.row(0, 60, [30 if x == 35 else x for x in range(72)] + [67, 68, 69, 70, 71, 77, 78, 79])


def xor(page):
    page.fill(4, 104, 9, 3, 0x3F)
    page.pixels[13, 106] = 0x30
    # The copy XORs 0x30 to 0. The keyed copy then XORs back only the unkeyed 0x0C.
    page.row(20, 110, [0, 0, 0, 0x30, 0, 0, 0, 0])
    page.pixels[0, 115] = page.pixels[20, 119] = 0x33
    page.fill(25, 101, 10, 8, 0xF0)
    page.fill(26, 102, 8, 6, 0x30)


def restored(page):
    page.fill(0, 100, 40, 20, 0x30)
    page.pixels[3, 100] = 0x0C


def bitmaps(page):
    page.fill(0, 140, 12, 8, 15)
    for x in (0, 4):
        page.row(x, 142, (3, 15, 5))
        page.row(x, 143, (8, 9, 10))


def raster(page):
    for row in range(4):
        page.row(100, 160 + row, [40 + (3 + 64 * row + x) % 61 for x in range(60)])


def text(page):
    page.text(100, 100, "Ag#", 5, 6)
    page.fill(100, 120, 24, 16, 7)
    page.text(100, 120, "Ag#", 9)
    # A set pixel goes through XOR twice, with the background and then with the foreground.
    page.text(0, 220, "".join(str(i % 10) for i in range(128)), 0x33 ^ 0x50 ^ 0x0F, 0x33 ^ 0x50)
    page.fill(200, 160, 16, 16, 7)
    page.text(200, 160, "EH", 5, 6, left=203)
    page.text(-3, 180, "EH", 5, 6, left=0)
    page.fill(300, 200, 40, 16, 7)
    page.text(300, 200, "Eg", 5, 6)


# In the order in which the probe shows them.
PICTURES = {"fills": [fills], "lines": [lines],
            "blits": [overlap, keyed, xor, restored, bitmaps, raster], "text": [text]}
FRAMES = 2_000_000  # clocks, more than three frames, for the last present to reach the screen


def main():
    mcp, kernel, image, *probes = sys.argv[1:]
    with Machine(mcp, kernel, image, "--graphics", "v2") as machine:
        machine.await_prompt("/>")
        machine.line(" ".join(["run /BIN/TST/GFXPROBE", *probes]))
        for name in probes or PICTURES:
            for picture in PICTURES[name]:
                label = picture.__name__
                machine.await_state(f"show {label}", lambda rows: rows[-1:] == [f"show {label}"])
                machine.step(FRAMES)
                page = Page()
                picture(page)
                page.compare(machine, label)
                machine.key("n")
        machine.await_line("LIBGFX core checks passed")
        machine.await_line("exit 0")
    print(f"libgfx: {' '.join(probes) or 'sessions and every picture'} passed")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
