# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Usage: cell_text.py REPLIES CALL:COLS:ROWS

Reads text back from the pixels of the V2 screen, which has no glyph plane to ask. REPLIES is what
aevum-mcp answered in a session (session.sh) and CALL the first of the frame_read calls that gui.sh's
text_read queued: raster tiles of 8 x 4 cells, left to right and then down. Prints a JSON object:
lines, the rows as text without their trailing blanks; ink and paper, each cell's palette indices,
the ink null in a blank cell; and edge, whether something crosses the cell's outermost pixels. A cell
that is no glyph of the font reads as U+FFFD. screen_line reads one row through a live session."""

import json
import sys
from collections import Counter
from pathlib import Path

FONT_FILE = Path(__file__).resolve().parents[3] / "build" / "font8x16.bin"
CELL_W, CELL_H = 8, 16
TILE_COLS, TILE_ROWS = 8, 4
UNKNOWN = "\ufffd"
# A pane's border (system/gui/border.HC) and a button's bevel cross the outer pixels of their edge
# cells, a rounded corner two more on row 14, and a focused window's title is shaded on two rows at the
# top and the foot. A cell that is no glyph as it stands is looked up again through each of these masks.
EDGES = (bytes([0, *[0x7E] * 13, 0x3C, 0]), bytes([0, 0, *[0xFF] * 12, 0, 0]))


def glyph_tables():
    font = FONT_FILE.read_bytes()
    chars = {0: " ", **{code: bytes([code]).decode("cp437") for code in range(1, 256)}}
    whole, inner = {}, [{} for _ in EDGES]
    # The printable ASCII characters come first, so they win over look-alikes.
    for code in [*range(32, 127), *range(0, 32), *range(127, 256)]:
        bits = font[CELL_H * code:CELL_H * (code + 1)]
        whole.setdefault(bits, chars[code])
        for mask, table in zip(EDGES, inner):
            table.setdefault(masked(bits, mask), chars[code])
    return whole, inner


def masked(bits, mask):
    return bytes(row & keep for row, keep in zip(bits, mask))


def read_cell(pixels, whole, inner):
    """The character, ink, paper and edge of a cell's rows of palette indices."""
    colours = [colour for colour, _ in Counter(b"".join(pixels)).most_common(2)]
    for paper in colours:
        bits = bytes(sum((p != paper) << (7 - i) for i, p in enumerate(row)) for row in pixels)
        looks = [(whole, bits, False), *((table, masked(bits, mask), True) for mask, table in zip(EDGES, inner))]
        for table, key, edge in looks:
            if key in table:
                inks = Counter(p for row in pixels[1:14] for p in row[1:7] if p != paper)
                return table[key], inks.most_common(1)[0][0] if inks else None, paper, edge
    return UNKNOWN, None, colours[0], True


def screen_rows(replies, call, cols, rows):
    """The rows of pixels that the tiles from call on hold."""
    out = [bytearray() for _ in range(rows * CELL_H)]
    for top in range(0, rows, TILE_ROWS):
        for _ in range(0, cols, TILE_COLS):
            for i, row in enumerate(replies[2000 + call]["rows"]):
                out[top * CELL_H + i] += bytes.fromhex(row)
            call += 1
    return out


def screen_line(tool, col, row, count):
    """The text of count cells from col on row of the live screen that tool reads."""
    pixels = [bytearray() for _ in range(CELL_H)]
    for x in range(CELL_W * col, CELL_W * (col + count), 64):
        width = min(64, CELL_W * (col + count) - x)
        for i, line in enumerate(tool("frame_read", layer="raster", x=x, y=CELL_H * row, w=width, h=CELL_H)["rows"]):
            pixels[i] += bytes.fromhex(line)
    tables = glyph_tables()
    return "".join(read_cell([line[x:x + CELL_W] for line in pixels], *tables)[0]
                   for x in range(0, CELL_W * count, CELL_W))


def main():
    path = sys.argv[1]
    call, cols, rows = map(int, sys.argv[2].split(":"))
    replies = {}
    for line in Path(path).read_text().splitlines():
        reply = json.loads(line)
        if isinstance(reply.get("id"), int) and reply["id"] > 2000:
            replies[reply["id"]] = reply["result"].get("structuredContent")
    pixels = screen_rows(replies, call, cols, rows)
    tables = glyph_tables()
    out = {"lines": [], "ink": [], "paper": [], "edge": []}
    for y in range(0, len(pixels), CELL_H):
        cells = [read_cell([row[x:x + CELL_W] for row in pixels[y:y + CELL_H]], *tables)
                 for x in range(0, cols * CELL_W, CELL_W)]
        out["lines"].append("".join(cell[0] for cell in cells).rstrip())
        for i, name in enumerate(("ink", "paper", "edge"), 1):
            out[name].append([cell[i] for cell in cells])
    print(json.dumps(out))


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
