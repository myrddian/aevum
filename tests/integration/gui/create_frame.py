# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Where CREATE's frame should be in a window body of a given size, checked against the image: a
column of the 28 pixel toolbar, the body and the 16 pixel status line; the body a split at 200
permille of the tree and the documents, which split at 780 permille over the Output pane. A split's
4 pixel divider takes its share from the room it leaves."""

from create_screen import BODY, bar_text, glyphs

TOOLBAR_H, STATUS_H, DIVIDER, STRIP_H = 28, 16, 4, 22
BUTTONS = 11
BUTTON_W = 22  # the face inside a button's 24 pixel bevel


def first(room, permille):
    return (room - DIVIDER) * permille // 1000


def runs(row):
    out, start = [], 0
    for i in range(1, len(row) + 1):
        if i == len(row) or row[i] != row[start]:
            out.append((row[start], i - start))
            start = i
    return out


def placed(desk, x, y, w, h):
    """The frame laid out over the body at (x, y), w by h."""
    middle = h - TOOLBAR_H - STATUS_H
    tree_w = first(w, 200)
    docs_x = x + tree_w + DIVIDER
    docs_h = first(middle, 780)
    output_y = y + TOOLBAR_H + docs_h + DIVIDER
    status, bar = desk.pixel(x + w - 2, y + h - 2), desk.pixel(x + w - 2, y + 2)
    pane = desk.pixel(x + 2, y + h - STATUS_H - 4)
    where = (x, y, w, h)
    # Status line: the last 16 rows, its own colour across the width and not above.
    assert desk.pixel(x + 2, y + h - 2) == status and desk.pixel(x + w - 2, y + h - STATUS_H - 1) != status, where
    # Toolbar: the bar's colour along its foot, and 11 button faces in a row.
    assert desk.pixel(x + w - 2, y + TOOLBAR_H - 1) == bar, where
    faces = [n for colour, n in runs(desk.region(x, y + 3, w, 1)[0]) if colour != bar and n == BUTTON_W]
    assert len(faces) == BUTTONS, (where, faces)
    # Tree: its pane up to the divider, from below the toolbar to above the status line.
    for py in (y + TOOLBAR_H + 2, y + h - STATUS_H - 4):
        assert desk.pixel(x + tree_w - 1, py) == pane and desk.pixel(x + tree_w + 1, py) != pane, (where, py)
    # Documents: their tab strip from the divider to the right edge, the view below it.
    strip = y + TOOLBAR_H + STRIP_H - 1
    assert desk.pixel(x + w - 2, strip) == bar and desk.pixel(x + w - 2, strip + 2) != bar, where
    assert desk.pixel(docs_x - 1, strip + 4) != desk.pixel(docs_x + 1, strip + 4), where
    # Output: its strip under the documents' divider, its list down to the status line.
    assert desk.pixel(x + w - 2, output_y - DIVIDER - 1) != bar, where
    assert desk.pixel(x + w - 2, output_y + STRIP_H - 1) == bar, where
    assert desk.pixel(x + w - 2, y + h - STATUS_H - 2) == pane, where


def colours(desk):
    """The title row's colour, at the left of the focused studio's title, and the status line's."""
    x, y, w, h = BODY
    return desk.pixel(x + 100, y - 8), desk.pixel(x + w - 2, y + h - 2)


def body(desk, title, status, x):
    top = [row[0] for row in desk.region(x + 100, 0, 1, 768)]
    # The screen's foot ends a window that reaches it, as the V2 desktop has no bottom rows.
    left = [row[0] for row in desk.region(x + 1, 0, 1, 768)] + [None]
    y = 16 + next((i for i in range(16, 768) if top[i] == title), 0) // 16 * 16
    bottom = next((i for i in range(y + 16, 769) if left[i - 1] == status and left[i] != status), None)
    if bottom is None:
        return None
    foot = desk.region(x, bottom - 1, 1024 - x, 1)[0]
    w = next((i for i in range(len(foot)) if foot[i] != status), len(foot))
    return x, y, w, bottom - y


def measure(desk, title, status, x=0):
    """The body (x, y, w, h) of the studio window at x, once the studio has drawn it at a new size:
    from below its 16 pixel title row, which starts on the first row of the title's colour, to the
    foot of its status line, and as wide as the status line's last row, which no text reaches."""
    last = None
    for _ in range(20):
        now = body(desk, title, status, x)
        if now and now == last:
            return now
        last = now
        desk.step()
    raise AssertionError(("the window did not settle", last))


def studio_layout(desk):
    """The bar shows CREATE's menus, the tree its project and the toolbar its 11 icon buttons."""
    assert bar_text(desk, 1, 40) == "Create File Edit View Project Build Help", bar_text(desk, 1, 40)
    x, y = BODY[0], BODY[1] + TOOLBAR_H
    rows = desk.region(x, y, 200, 16)
    labels = [glyphs(rows, dx, 0, 6) for dx in range(0, 192 - 48)]
    assert "studio" in labels, labels
    placed(desk, *BODY)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
