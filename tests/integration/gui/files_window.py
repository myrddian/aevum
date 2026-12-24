# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Read the file explorer's window (/BIN/FILES, system/files) back from the raster, and work it."""

import itertools
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from compact_bench import DOWN, UP, motion, settle  # noqa: E402
from menus import act, char, click, park, tap  # noqa: E402
from props_window import Screen  # noqa: E402

FILES = 1  # its place in the desktop's icon column
RIGHT = [0x03010003, 0x03000003]
ENTER, ESCAPE, BACKSPACE, TAB, F2, DELETE, HOME, END = 40, 41, 42, 43, 59, 76, 74, 77
PAGE_DOWN, FILES_ICON = 78, (60, 148)
ARROW = {"right": 79, "left": 80, "down": 81, "up": 82}
CUT, COPY, PASTE = 24, 3, 22
# The body's corner when only the shell is open, and what it holds, from that corner.
X, Y, WIDTH, HEIGHT = 224, 160, 800, 512
ROW = 18
LIST_X, LIST_Y, KIND_X, SIZE_END = 246, 62, 515, 787
HEAD_Y, BAR_W = 43, 16
TREE_X, TREE_Y = 49, 42
TITLES = ["Files", "New Folder", "Rename", "The name is taken", "Put Back", "Delete for good", "Empty Trash", "Properties"]
LABELS = ["OK", "Cancel", "Keep Both", "Replace", "Create", "Rename", "Put Back", "Delete", "Empty Trash"]
BUTTONS = {"back": 20, "forward": 44, "up": 68, "new": 100, "cut": 132, "copy": 156, "paste": 180, "trash": 212}


class Files:
    """What the window shows now, with the pointer out of its way unless something is dragged."""

    def __init__(self, m, x=X, y=Y, dragging=False):
        if not dragging:
            park(m)
        self.m, self.x, self.y = m, x, y
        self.screen = Screen(m, y & ~63, (y + HEIGHT + 63) & ~63)
        self.path = self.at(238, 10, 60).split("?")[0].rstrip()
        self.status = self.at(8, HEIGHT - 20, 96)
        self.rows = []
        bar = 0 if self.at(KIND_X, HEAD_Y, 4) == "Kind" else BAR_W  # the scroll bar takes its room from the names
        for i in range(21):
            name = self.at(LIST_X, LIST_Y + ROW * i, 31)
            if not name:
                break
            size = self.screen.text(x + SIZE_END - bar - 96, y + LIST_Y + ROW * i, 12).strip()
            self.rows.append((name, self.at(KIND_X - bar, LIST_Y + ROW * i, 18), size))
        self.names = [row[0] for row in self.rows]
        self.tree = []  # (depth, name) from the top of what shows
        for i in range(24):
            row = [(d, self.at(TREE_X + 16 * d, TREE_Y + ROW * i, 18 - 2 * d)) for d in range(6)]
            named = [(d, name) for d, name in row if name and "?" not in name and name[0] != " "]
            if not named:
                break
            self.tree.append(named[0])

    def at(self, x, y, count):
        return self.screen.text(self.x + x, self.y + y, count).rstrip()

    def spot(self, name):
        """Where the list has name."""
        return self.x + LIST_X + 12, self.y + LIST_Y + 8 + ROW * self.names.index(name)

    def node(self, name):
        i = [n.split(" (")[0] for _, n in self.tree].index(name)  # the Trash says how much it holds
        return self.x + TREE_X + 16 * self.tree[i][0] + 12, self.y + TREE_Y + 8 + ROW * i

    def twist(self, name):
        x, y = self.node(name)
        return x - 40, y

    def empty(self):
        return self.x + LIST_X + 100, self.y + LIST_Y + 8 + ROW * (len(self.names) + 1)

    def button(self, name):
        return self.x + BUTTONS[name], self.y + 18


class Ask:
    """The question or message over the window, laid out as system/files/ask.c does: its title, its lines
    and where its buttons are. The title is None when there is none."""

    def __init__(self, m):
        self.title, self.lines, self.at = None, [], {}
        park(m)
        screen = Screen(m, Y & ~63, (Y + HEIGHT + 63) & ~63)
        for lines in range(1, 6):
            for field in (0, 24):
                h = 92 + 20 * lines + field
                y = Y + (HEIGHT - h) // 2
                for w in range(320, WIDTH - 15, 8):
                    x = X + (WIDTH - w) // 2
                    title = next((t for t in TITLES if screen.text(x + 16, y + 4, len(t) + 1).rstrip() == t), None)
                    if title and not self.title:
                        self.title, self.field = title, bool(field)
                        self.lines = [screen.text(x + 16, y + 36 + 20 * i, (w - 32) // 8).rstrip() for i in range(lines)]
                        self.buttons(screen, x + w - 16, y + h - 36)

    def buttons(self, screen, right, y):
        while True:
            for label in LABELS:
                w = max(72, 8 * len(label) + 24)
                if screen.text(right - w + (w - 8 * len(label)) // 2, y + 4, len(label)) == label:
                    self.at[label] = (right - w // 2, y + 12)
                    right -= w + 8
                    break
            else:
                return

    def text(self):
        return " ".join(self.lines)


def answer(m, label):
    click(m, *Ask(m).at[label])
    settle(m, 1)


def open_files(m):
    act(m, motion(60, 68 + 80 * FILES))
    act(m, DOWN, UP, DOWN, UP)
    settle(m, 3)
    return Files(m)


MENUS = [["Open", "Open as Text", "", "Cut", "Copy", "Rename...", "", "Move to Trash", "", "Properties..."],
         ["Open", "", "Cut", "Copy", "Rename...", "", "Move to Trash", "", "Properties..."],
         ["New Folder...", "Paste", "", "Properties..."],
         ["Put Back", "Delete for Good...", "", "Properties..."],
         ["Empty Trash...", "", "Properties..."]]


class Popup:
    """The menu that a right press at px, py opened, laid out as system/libkit/popup.c does."""

    def __init__(self, m, px, py):
        screen = Screen(m, Y & ~63, (Y + HEIGHT + 63) & ~63)
        # A pointer position reaches the machine in coarser steps than pixels.
        for items, dx, dy in itertools.product(MENUS, (0, 1, -1), (0, 1, -1)):
            self.at = self.read(screen, items, px + dx, py + dy)
            if self.at:
                return

    @staticmethod
    def read(screen, items, px, py):
        w = 52 + 8 * max(len(item) for item in items)
        h = 8 + sum(24 if item else 9 for item in items)
        x, y = X + max(0, min(px - X, WIDTH - w)), Y + max(0, min(py - Y, HEIGHT - h)) + 4
        at = {}
        for item in items:
            if item and screen.text(x + 36, y + 4, len(item)) != item:
                return {}
            if item:
                at[item] = (x + 40 + 4 * len(item), y + 12)
            y += 24 if item else 9
        return at


def menu(m, x, y):
    act(m, motion(x, y), *RIGHT)
    settle(m, 1)
    return Popup(m, x, y)


def choose(m, name, item):
    """Chooses item from the menu of name in the list."""
    popup = menu(m, *Files(m).spot(name))
    assert item in popup.at, (item, popup.at)
    click(m, *popup.at[item])
    settle(m, 1)


def running(m, name="FILES"):
    return [t["name"] for t in m.tool("task_list")["tasks"]].count(name)


def key(m, code):
    act(m, *tap(code))


def control(m, code):
    act(m, char(chr(code)))


def typed(m, line):
    """In parts that the machine's input queue has room for."""
    for i in range(0, len(line), 8):
        act(m, *[char(c) for c in line[i:i + 8]])


def erase(m, count):
    for _ in range(count):
        key(m, BACKSPACE)


def double(m, x, y):
    act(m, motion(x, y))
    act(m, DOWN, UP, DOWN, UP)
    settle(m, 2)


def go(m, path):
    """Types path in the field above the list."""
    click(m, X + 600, Y + 18)
    key(m, END)
    erase(m, len(Files(m).path))
    typed(m, path)
    key(m, ENTER)
    settle(m, 2)
    return Files(m)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
