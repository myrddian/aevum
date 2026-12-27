# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Build LIBKIT's toolbar icon atlas, /SYS/ICONS/TOOLBAR.ICN (spec/abi/libgui-v1.md).

The file is a 32-bit little-endian icon count, then 16 x 16 bytes per icon, row by row. Byte 0 is
transparent; any other byte is a palette index. The icons use the workstation colours, palette
entries 64 to 95 (system/gui/workstation.py), in the order of LIBKIT's KIT_ICON_* numbers.
Usage: icons.py OUT."""

import struct
import sys

SIZE = 16

# Workstation colour numbers, drawn at palette index 64 + n.
INK, NIGHT, SLATE, STEEL, SILVER, MIST, SNOW, WHITE = range(8)
VIOLET, BLUE, LIGHT_BLUE = 24, 25, 26
AMBER, GOLD, CREAM = 18, 19, 20
RED, ROSE = 21, 22
GREEN, LIME = 28, 29
BROWN = 17


class Icon:
    def __init__(self):
        self.pixels = bytearray(SIZE * SIZE)

    def dot(self, x, y, colour):
        if 0 <= x < SIZE and 0 <= y < SIZE:
            self.pixels[y * SIZE + x] = 64 + colour

    def box(self, x, y, w, h, colour):
        for row in range(y, y + h):
            for column in range(x, x + w):
                self.dot(column, row, colour)

    def frame(self, x, y, w, h, fill, edge=INK):
        self.box(x, y, w, h, edge)
        self.box(x + 1, y + 1, w - 2, h - 2, fill)

    def line(self, x0, y0, x1, y1, colour):
        steps = max(abs(x1 - x0), abs(y1 - y0), 1)
        for i in range(steps + 1):
            self.dot(x0 + round((x1 - x0) * i / steps), y0 + round((y1 - y0) * i / steps), colour)

    def ring(self, cx, cy, r, colour, fill=None):
        for y in range(SIZE):
            for x in range(SIZE):
                d = (x - cx) ** 2 + (y - cy) ** 2
                if d <= r * r:
                    self.dot(x, y, colour if d > (r - 1) ** 2 or fill is None else fill)

    def triangle(self, points, colour, edge=INK):
        """Fills the triangle given by three (x, y) points with an outline in edge."""
        (ax, ay), (bx, by), (cx, cy) = points
        for y in range(SIZE):
            for x in range(SIZE):
                d1 = (bx - ax) * (y - ay) - (by - ay) * (x - ax)
                d2 = (cx - bx) * (y - by) - (cy - by) * (x - bx)
                d3 = (ax - cx) * (y - cy) - (ay - cy) * (x - cx)
                if (d1 >= 0 and d2 >= 0 and d3 >= 0) or (d1 <= 0 and d2 <= 0 and d3 <= 0):
                    self.dot(x, y, colour)
        for start, end in ((points[0], points[1]), (points[1], points[2]), (points[2], points[0])):
            self.line(*start, *end, edge)


def page(icon, x, y, w, h, fill=WHITE):
    """A sheet with its top right corner folded."""
    icon.frame(x, y, w, h, fill)
    for i in range(4):
        icon.pixels[(y + i) * SIZE + x + w - 4 + i:(y + i) * SIZE + x + w] = bytes(4 - i)
    icon.line(x + w - 4, y, x + w - 4, y + 3, INK)
    icon.line(x + w - 4, y + 3, x + w - 1, y + 3, INK)
    icon.line(x + w - 4, y, x + w - 1, y + 3, INK)
    icon.line(x + w - 1, y + 3, x + w - 1, y + h - 1, INK)


def new():
    icon = Icon()
    page(icon, 3, 1, 10, 14)
    return icon


def file():
    icon = new()
    for y in (6, 8, 10, 12):
        icon.box(5, y, 6, 1, STEEL)
    return icon


def folder(icon=None):
    icon = icon or Icon()
    icon.frame(1, 3, 6, 3, AMBER)
    icon.frame(1, 4, 14, 10, GOLD)
    icon.box(2, 5, 12, 1, CREAM)
    return icon


def open_():
    icon = Icon()
    icon.frame(1, 3, 6, 3, AMBER)
    icon.frame(1, 4, 12, 10, AMBER)
    icon.triangle(((4, 8), (15, 8), (12, 13)), GOLD)
    icon.triangle(((4, 8), (1, 13), (12, 13)), GOLD)
    return icon


def save():
    icon = Icon()
    icon.frame(1, 1, 14, 14, BLUE)
    icon.box(4, 1, 8, 5, SILVER)
    icon.box(9, 2, 2, 3, NIGHT)
    icon.frame(3, 9, 10, 6, WHITE)
    icon.box(5, 11, 6, 1, STEEL)
    return icon


def cut():
    icon = Icon()
    icon.line(4, 1, 10, 10, SLATE)
    icon.line(11, 1, 5, 10, SLATE)
    icon.ring(4, 12, 3, INK, RED)
    icon.ring(11, 12, 3, INK, RED)
    icon.ring(4, 12, 1, INK, WHITE)
    icon.ring(11, 12, 1, INK, WHITE)
    return icon


def copy():
    icon = Icon()
    page(icon, 1, 1, 9, 11, MIST)
    page(icon, 6, 4, 9, 11)
    return icon


def paste():
    icon = Icon()
    icon.frame(2, 2, 12, 13, BROWN)
    icon.frame(5, 1, 6, 3, SILVER)
    icon.frame(4, 5, 8, 9, WHITE)
    for y in (7, 9, 11):
        icon.box(6, y, 4, 1, STEEL)
    return icon


def undo():
    """A curved arrow: a reversed C from the top, its head pointing left."""
    icon = Icon()
    for y in range(SIZE):
        for x in range(8, SIZE):
            if 3.5 ** 2 <= (x - 8) ** 2 + (y - 9) ** 2 <= 5.5 ** 2:
                icon.dot(x, y, BLUE)
    icon.box(4, 13, 4, 2, BLUE)
    icon.box(6, 4, 2, 2, BLUE)
    icon.triangle(((1, 5), (6, 1), (6, 9)), LIGHT_BLUE)
    return icon


def find():
    icon = Icon()
    icon.ring(6, 6, 5, INK, LIGHT_BLUE)
    icon.dot(4, 4, WHITE)
    icon.dot(5, 3, WHITE)
    for i in range(4):
        icon.box(9 + i, 10 + i, 3, 2, BROWN)
    return icon


def build():
    icon = Icon()
    icon.frame(1, 2, 10, 5, SLATE)
    icon.box(2, 3, 8, 1, STEEL)
    icon.frame(5, 6, 3, 9, BROWN)
    return icon


def run():
    icon = Icon()
    icon.triangle(((4, 2), (13, 8), (4, 14)), LIME)
    return icon


def split():
    icon = Icon()
    icon.frame(1, 2, 14, 12, WHITE)
    icon.box(1, 2, 14, 2, VIOLET)
    icon.box(8, 2, 1, 12, INK)
    return icon


def arrow(points):
    def draw():
        icon = Icon()
        icon.triangle(points, SLATE)
        return icon
    return draw


def gear():
    icon = Icon()
    for dx, dy in ((0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1)):
        reach = 4 if dx and dy else 6
        icon.frame(6 + dx * reach, 6 + dy * reach, 4, 4, SLATE)
    icon.ring(8, 8, 5, INK, SLATE)
    icon.ring(8, 8, 2, INK, SILVER)
    return icon


def close():
    icon = Icon()
    for i in range(10):
        icon.box(3 + i, 3 + i, 2, 1, INK)
        icon.box(11 - i, 3 + i, 2, 1, INK)
    return icon


def trash():
    icon = Icon()
    icon.frame(6, 1, 4, 3, SILVER)
    icon.frame(3, 4, 10, 11, SILVER)
    icon.frame(2, 3, 12, 3, MIST)
    for x in (5, 7, 10):
        icon.box(x, 7, 1, 6, SLATE)
    return icon


def tree(shut):
    def draw():
        icon = Icon()
        icon.frame(3, 3, 9, 9, WHITE, STEEL)
        icon.box(5, 7, 5, 1, INK)
        if shut:
            icon.box(7, 5, 1, 5, INK)
        return icon
    return draw


# In KIT_ICON_* order: NEW 0 to TRASH 21.
ICONS = [new, open_, save, cut, copy, paste, undo, find, build, run, split, folder, file,
         arrow(((8, 3), (14, 12), (2, 12))), arrow(((2, 4), (14, 4), (8, 13))),
         arrow(((3, 8), (12, 2), (12, 14))), arrow(((4, 2), (13, 8), (4, 14))),
         gear, close, tree(False), tree(True), trash]


def main():
    data = bytearray(struct.pack("<I", len(ICONS)))
    for draw in ICONS:
        data += draw().pixels
    with open(sys.argv[1], "wb") as out:
        out.write(data)


main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
