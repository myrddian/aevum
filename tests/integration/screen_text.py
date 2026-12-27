# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Read text that a program drew on the V2 raster in the 8 x 16 kernel font."""

from pathlib import Path
from typing import NamedTuple

FONT = Path("build/font8x16.bin").read_bytes()
SHAPES = {FONT[code * 16:code * 16 + 16]: chr(code) for code in range(126, 32, -1)}
MAX = 64  # frame_read's limit on each side


class Cell(NamedTuple):
    char: str
    ink: int
    paper: int


def read_cell(rows):
    """One cell of 16 rows of 8 colour indices. An unknown shape reads as a NUL."""
    colors = sorted(set(b"".join(rows)))
    if len(colors) == 1:
        return Cell(" ", colors[0], colors[0])
    if len(colors) == 2:
        for ink, paper in (colors, colors[::-1]):
            shape = bytes(sum(128 >> bit for bit in range(8) if row[bit] == ink) for row in rows)
            if shape in SHAPES:
                return Cell(SHAPES[shape], ink, paper)
    return Cell("\0", colors[0], colors[-1])


def cells(machine, x, y, w, h):
    """The w x h cells from column x and row y of the front raster."""
    raster = [b""] * (h * 16)
    for top in range(0, h * 16, MAX):
        for left in range(0, w * 8, MAX):
            block = machine.tool("frame_read", layer="raster", x=x * 8 + left, y=y * 16 + top,
                                 w=min(MAX, w * 8 - left), h=min(MAX, h * 16 - top))["rows"]
            for i, row in enumerate(block, top):
                raster[i] += bytes.fromhex(row)
    return [[read_cell([row[col * 8:col * 8 + 8] for row in raster[line * 16:line * 16 + 16]])
             for col in range(w)] for line in range(h)]


def text(machine, x, y, w, h):
    return "\n".join("".join(cell.char for cell in row).rstrip() for row in cells(machine, x, y, w, h))

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
