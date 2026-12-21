# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""CREATE's code view in a studio window at BODY with the tree and the Output pane shown: a caret
placed by a click, the ScrollBar, the editor keys, the error line of a failed build and an edit
of the starter that the game then shows."""

from pathlib import Path

from create_screen import BODY, CTRL, ENTER, chars, key, motion, tap
from create_frame import DIVIDER, STATUS_H, STRIP_H, TOOLBAR_H, first

# The code view's text starts after a gutter of line numbers, one 16 pixel row a line.
VIEW_X = BODY[0] + first(BODY[2], 200) + DIVIDER
VIEW_Y = BODY[1] + TOOLBAR_H + STRIP_H
GUTTER, ROW, BAR_W = 48, 16, 16
DELETE, KEY_Z, PAGE_UP, UP = 76, 29, 75, 82
F10 = 0x01010043
# FRIENDLY's face role, in which keywords show, and its error role.
KEYWORD, ERROR = 75, 2


def park(desk):
    """Moves the pointer, which is drawn into the image, off the code's text."""
    desk.act(motion(BODY[2] - 64, VIEW_Y + 8 * ROW), ticks=2)


def cell(line, col, top=0):
    """The top left of the character at line and column, both from 1, with top lines scrolled
    away."""
    return VIEW_X + GUTTER + 8 * (col - 1), VIEW_Y + ROW * (line - 1 - top)


def first_line(desk, number):
    """Whether the first row's line number, right aligned in the gutter, is number."""
    text = str(number)
    return desk.find(text, VIEW_X + 40 - 8 * len(text), VIEW_Y, 1, 1)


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


def theme(desk, name):
    desk.m.tool("console_send", id=1, events=[F10] + chars("theme %s\n" % name))
    desk.wait(lambda: "GUI theme " + name in desk.lines(1), "theme " + name)
    desk.step(4)


def code_work_theme(desk):
    """WORK has only black and white, so its keywords and comments show inverted: on line 10 of
    the starter, static is white on black and x black on white, as is the comment on line 8."""
    park(desk)
    theme(desk, "WORK")
    keyword, plain, comment = cell(10, 1), cell(10, 12), cell(8, 1)

    def inverted():
        return desk.pixel(*keyword) == desk.pixel(*comment) != desk.pixel(*plain)

    # The boot shells' TERM windows redraw for the theme too, so the code view may take a few frames.
    try:
        desk.wait(inverted, "the WORK theme's inverted keywords", ticks=20)
    except AssertionError:
        raise AssertionError((desk.pixel(*keyword), desk.pixel(*comment), desk.pixel(*plain))) from None
    assert desk.find("static", *keyword, 1, 1), "static unreadable"
    theme(desk, "FRIENDLY")


def code_error_line(desk, line, top):
    """The line is filled with the error role and the one above it is not."""
    x, y = cell(line, 20, top)
    assert desk.pixel(x, y + 2) == ERROR, desk.pixel(x, y + 2)
    assert desk.pixel(x, y - ROW + 2) != ERROR


def code_goto(desk, list_x, list_y, rows):
    """/WORK/BROKEN's GAME.C has 60 lines of which line 50, @, fails, out of view at first. Enter on
    the diagnostic in the Output pane moves the caret to line 50, at the foot of the view, which
    the status line reports, with the line marked as the error's. Page Up returns to line 1."""
    assert first_line(desk, 1) and status_says(desk, "Ln 1, Col 1"), "not at line 1"
    desk.click(list_x + 64, list_y + 8, ticks=2)
    desk.act(*tap(ENTER), ticks=2)
    park(desk)
    top = 50 - rows
    assert status_says(desk, "Ln 50, Col 1"), "the caret is not on line 50"
    assert first_line(desk, top + 1), "line 50 is not the last row"
    code_error_line(desk, 50, top)
    desk.click(*cell(top + 1, 1, top), ticks=2)
    desk.act(*tap(PAGE_UP), *tap(PAGE_UP), ticks=2)
    assert first_line(desk, 1), "Page Up did not return to line 1"


def code_clamp(desk):
    """A click past the end of line 10 puts the caret at its end; Up takes it to the end of the
    shorter line 9."""
    x, y = cell(10, 40)
    desk.click(x, y + 6, ticks=2)
    assert status_says(desk, "Ln 10, Col 11"), "the click did not stop at the end of line 10"
    desk.act(*tap(UP), ticks=2)
    assert status_says(desk, "Ln 9, Col 10"), "Up did not keep the caret within line 9"


def code_scroll(desk, output_y, rows):
    """Three clicks on the bar's down arrow show line 4 first, so that the first // line 3 in the
    text is line 30's."""
    x, y, w, h = BODY
    park(desk)
    for _ in range(3):
        desk.click(x + w - BAR_W // 2, output_y - DIVIDER - 8, ticks=2)
    park(desk)
    assert first_line(desk, 4), "line 4 is not first"
    assert desk.find("// line 4", *cell(4, 1, 3), 1, 1), "no // line 4 on the first row"
    found = desk.find("// line 3", *cell(1, 1), 1, ROW * (rows - 1))
    assert found == cell(30, 1, 3), found


def code_scroll_end(desk, output_y, rows):
    """A press on the track below the thumb pages down, as far as the last line, 61, which the
    final newline leaves empty, on the last row. Then neither the track nor the arrow scrolls."""
    x, y, w, h = BODY
    track = (x + w - BAR_W // 2, output_y - DIVIDER - BAR_W - 4)
    top = 61 - rows
    for _ in range(3):
        desk.click(*track, ticks=2)
    park(desk)
    assert first_line(desk, top + 1), "not scrolled to the end"
    assert desk.find("// line 60", *cell(60, 1, top), 1, 1), "line 60 not on the row above the last"
    desk.click(*track, ticks=2)
    desk.click(x + w - BAR_W // 2, output_y - DIVIDER - 8, ticks=2)
    park(desk)
    assert first_line(desk, top + 1), "scrolled past the end"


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
