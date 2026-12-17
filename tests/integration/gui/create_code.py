# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""CREATE's code view in a studio window at BODY with the tree and the Output pane shown: a caret
placed by a click, the ScrollBar, the editor keys, the error line of a failed build and an edit
of the starter that the game then shows."""

from pathlib import Path

from create_screen import BODY, CTRL, chars, key, motion, tap
from create_frame import DIVIDER, STATUS_H, STRIP_H, TOOLBAR_H, first

# The code view's text starts after a gutter of line numbers, one 16 pixel row a line.
VIEW_X = BODY[0] + first(BODY[2], 200) + DIVIDER
VIEW_Y = BODY[1] + TOOLBAR_H + STRIP_H
GUTTER, ROW, BAR_W = 48, 16, 16
DELETE, KEY_Z = 76, 29
# FRIENDLY's face role, in which keywords show, and its error role.
KEYWORD, ERROR = 75, 2


def park(desk):
    """Moves the pointer, which is drawn into the image, off the code's text."""
    desk.act(motion(BODY[2] - 64, VIEW_Y + 8 * ROW), ticks=2)


def cell(line, col):
    """The top left of the character at line and column, both from 1, with no scrolling."""
    return VIEW_X + GUTTER + 8 * (col - 1), VIEW_Y + ROW * (line - 1)


def status_says(desk, text):
    x, y, w, h = BODY
    return desk.find(text, x + w // 2, y + h - STATUS_H, w // 2 - 8 * len(text), 1)


def code_click_caret(desk):
    """A click on line 5, column 3 puts the caret there, which the status line reports."""
    x, y = cell(5, 3)
    desk.click(x + 2, y + 6, ticks=2)
    assert status_says(desk, "Ln 5, Col 3"), "the status line does not report Ln 5, Col 3"


def code_keys(desk):
    """A typed letter shows at the caret and moves it; Ctrl+Z restores the line as it was."""
    park(desk)
    x, y = cell(5, 1)
    before = desk.region(x, y, 320, ROW)
    desk.act(*chars("Q"), ticks=2)
    assert status_says(desk, "Ln 5, Col 4")
    assert desk.find("Q", *cell(5, 3), 1, 1), "no Q at the caret"
    desk.act(key(CTRL), *tap(KEY_Z), key(CTRL, False), ticks=2)
    assert desk.region(x, y, 320, ROW) == before, "Ctrl+Z did not restore line 5"
    assert status_says(desk, "Ln 5, Col 3")


def code_error_line(desk):
    """After the failed build of /WORK/BROKEN, whose line 1 is @, that line is filled with the
    error role and the next one is not."""
    x, y = cell(1, 20)
    assert desk.pixel(x, y + 2) == ERROR, desk.pixel(x, y + 2)
    assert desk.pixel(x, y + ROW + 2) != ERROR


def code_scroll(desk, output_y):
    """/WORK/BROKEN's GAME.C has 60 lines. Three clicks on the bar's down arrow show line 4 first."""
    x, y, w, h = BODY
    assert desk.find("1", VIEW_X, VIEW_Y, GUTTER - 8, 1), "line 1 is not first"
    for _ in range(3):
        desk.click(x + w - BAR_W // 2, output_y - DIVIDER - 8, ticks=2)
    assert desk.find("4", VIEW_X, VIEW_Y, GUTTER - 8, 1), "line 4 is not first"
    assert not desk.find("1", VIEW_X, VIEW_Y, GUTTER - 16, 1)


def edit_starter(desk, lang):
    """Changes the starter's x = 1, or (defparameter *x* 1) in Lisp, to 2 through the code view: a
    click before the 1, then 2 and Delete. The line shows a keyword in the keyword role."""
    lisp = lang == "lisp"
    lines = Path("system/create/start.lsp" if lisp else "system/create/start.c").read_text().splitlines()
    prefix = "(defparameter *x* " if lisp else "static int x = "
    line = next(i for i, s in enumerate(lines) if s.startswith(prefix)) + 1
    rows = desk.region(*cell(line, 1), 8 * len(prefix), ROW)
    assert any(KEYWORD in row for row in rows), (lang, rows)
    x, y = cell(line, len(prefix) + 1)
    desk.click(x + 2, y + 6, ticks=2)
    desk.act(*chars("2"), *tap(DELETE), ticks=2)
    park(desk)
    assert desk.find("2", x, y, 1, 1), "no 2 in the source"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
