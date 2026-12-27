# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Read a desktop object's menu and its Properties window (/BIN/PROPS, system/props) back from the raster.
Both draw smooth text, whose shades a reader tells from the paper, or its thresholded form when the display
has no shades to spare or draws in software."""

from pathlib import Path

W, H, TILE = 1024, 768, 64
SMOOTH = Path("build/font8x16_smooth.bin").read_bytes()
CLASSIC = Path("build/font8x16.bin").read_bytes()
MENU_ITEMS = ["Open", "Make Shadow", "Pin to Desktop", "Lisp Listener", "Properties..."]


def shade(code, i):
    """The nibble, 1 to 15, that pixel i of the glyph has in the smooth atlas (system/gui/smooth_text.HC)."""
    return 1 + (SMOOTH[64 * code + i // 2] >> (4 * (i & 1)) & 15) * 14 // 15


GLYPHS = {}
for code in range(32, 127):
    GLYPHS.setdefault(tuple(((shade(code, i) - 1) * 4 + 7) // 14 > 0 for i in range(128)), chr(code))
    GLYPHS.setdefault(tuple(shade(code, i) >= 8 for i in range(128)), chr(code))
    # Classic text leaves its first row to a card's edge and its last to the menu bar's underline.
    rows = CLASSIC[16 * code + 1:16 * code + 15]
    for bits in (rows, bytes(r | r >> 1 for r in rows)):
        GLYPHS.setdefault(bytes(bits), chr(code))
        GLYPHS.setdefault(bytes(bits[1:-1]), chr(code))  # a title bar's edges take two


class Screen:
    """The raster as it is now, or the rows from top to bottom of it."""

    def __init__(self, m, top=0, bottom=H):
        self.top = top
        self.rows = []
        for y in range(top, bottom, TILE):
            h = min(TILE, bottom - y)
            tiles = [m.tool("frame_read", layer="raster", x=x, y=y, w=TILE, h=h)["rows"] for x in range(0, W, TILE)]
            self.rows += [bytes.fromhex("".join(tile[i] for tile in tiles)) for i in range(h)]

    def cell(self, x, y):
        data = b"".join(row[x:x + 8] for row in self.rows[y - self.top:y - self.top + 16])
        paper = max(set(data), key=data.count)
        found = GLYPHS.get(tuple(p != paper for p in data))
        if found is None:
            rows = bytes(sum((p != paper) << (7 - i) for i, p in enumerate(data[r:r + 8])) for r in range(8, 120, 8))
            found = GLYPHS.get(rows) or GLYPHS.get(rows[1:-1], "?")
        return found

    def text(self, x, y, count):
        return "".join(self.cell(x + 8 * i, y) for i in range(count) if x + 8 * i + 8 <= W)

    def value(self, x, y, count):
        """As text, ending at two blanks or at what is no glyph, such as a text field's caret."""
        return self.text(x, y, count).split("  ")[0].split("?")[0].rstrip()


class Props:
    """The Properties window on the screen: x and y are the corner of its body."""

    def __init__(self, screen, x, y):
        self.x, self.y = x, y
        self.name = screen.value(x + 106, y + 47, 41) or screen.value(x + 104, y + 47, 41)
        self.message = screen.value(x + 104, y + 96, 41)
        self.tray = screen.value(x + 28, y + 136, 50)
        self.facts = {}
        for i in range(5):
            label = screen.value(x + 16, y + 202 + 24 * i, 10)
            if label:
                self.facts[label] = screen.value(x + 104, y + 202 + 24 * i, 42)
        self.foot = y + (360 if "Points to" in self.facts else 328)
        self.icon = [i for i in range(7) if self.framed(screen, i)]

    def framed(self, screen, i):
        """Whether picture i of the row has the frame of the chosen one: a line of one colour above it,
        apart from the tray's."""
        x, y = self.x + 20 + 60 * i, self.y + 119 - screen.top
        line = set(screen.rows[y][x:x + 56])
        return len(line) == 1 and line != set(screen.rows[y + 1][x - 3:x])

    def button(self, name):
        return self.x + {"Open": 52, "Cancel": 316, "Save": 404}[name], self.foot + 12

    def picture(self, i):
        return self.x + 48 + 60 * i, self.y + 144

    def field(self):
        return self.x + 300, self.y + 55


def props(m):
    """The Properties window that shows, or None. Windows lie on whole cells."""
    screen = Screen(m)
    for y in range(218, H - 60, 16):
        for x in range(16, W - 400, 8):
            if screen.cell(x, y) == "K" and screen.text(x, y, 4) == "Kind" and screen.text(x, y + 24, 1) in "OP":
                return Props(screen, x - 16, y - 202)
    return None


class Menu:
    """The open object menu whose card has its corner at x, y: its items, and where each is."""

    def __init__(self, m, x, y, count):
        height = 24 * count + 12
        self.x, self.y = x, y
        top = y + ((height + 15) // 16 * 16 - height) // 2
        self.at = {}
        self.icons = {}
        screen = Screen(m, y & ~63, min(H, (y + height + 80) & ~63))
        for i in range(count):
            row = top + 24 * i + (12 if i == count - 1 else 0)
            label = screen.value(x + 36, row + 4, 16)
            self.at[label] = (x + 120, row + 12)
            box = [screen.rows[r - screen.top][x + 10:x + 26] for r in range(row + 4, row + 20)]
            self.icons[label] = b"".join(box)

    def items(self):
        return list(self.at)


def menu_at(m, px, py, count=4):
    """The menu a right press at px, py opened, which keeps clear of the screen's edge and the taskbar."""
    height = (24 * count + 12 + 15) // 16 * 16
    return Menu(m, min(px & ~7, W - 176), max(16, min(py & ~15, 752 - height)), count)


# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
