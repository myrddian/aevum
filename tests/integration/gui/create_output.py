# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""CREATE's Output pane: a double click on a diagnostic, the error line that an edit clears, a failed
Run, and diagnostics that name another file or no line, which do nothing."""

import subprocess

from create_screen import BODY, CTRL, F5, chars, key, motion, tap
from create_frame import DIVIDER, first
from create_code import ERROR, GUTTER, KEY_Z, ROW, VIEW_X, VIEW_Y, cell, code_error_line, first_line, park, status_says

DOWN, UP = 0x03010001, 0x03000001
VIEW, BUILD = 18, 31


def output_fixtures(folder, disk, world):
    """/WORK/FOREIGN's GAME.C includes LIBC.O, whose line 2 fails, so that the diagnostic names LIBC.O,
    and /WORK/LISPBAD's GAME.LSP is not a Lisp program."""
    (folder / "GAME.C").write_text('#include "LIBC.O"\n' + "// filler\n" * 7 + "void update(void) {}\n")
    (folder / "LIBC.O").write_text("int a;\n@\n")
    (folder / "GAME.LSP").write_text(";; filler\n" * 8 + "(foo (\n")
    (folder / "WORLD.DAT").write_bytes(world)
    for project, names in (("FOREIGN", ("GAME.C", "LIBC.O", "WORLD.DAT")), ("LISPBAD", ("GAME.LSP", "WORLD.DAT"))):
        subprocess.run(["build/cons32-disk", disk, "mkdir", "/WORK/" + project], check=True)
        for name in names:
            subprocess.run(["build/cons32-disk", disk, "put", folder / name, "/WORK/%s/%s" % (project, name)],
                           check=True)


def output_geometry(desk):
    """The Output pane's top, its list's first row and the code view's rows, with the pane shown."""
    x, y, w, h = BODY
    output_y = y + 28 + first(h - 44, 780) + DIVIDER
    return x + first(w, 200) + DIVIDER + 18, output_y + 22, output_y, (output_y - DIVIDER - VIEW_Y) // ROW


def double_click(desk, x, y):
    desk.act(motion(x, y), DOWN, UP, DOWN, UP, ticks=2)


def build_error_jump(desk, list_x, list_y, rows):
    """A double click on the diagnostic for line 50 of GAME.C moves the caret there, as Enter does.
    The first edit that follows clears the error's fill, and Ctrl+Z restores the line."""
    assert first_line(desk, 1) and status_says(desk, "Ln 1, Col 1"), "not at line 1"
    double_click(desk, list_x + 64, list_y + 8)
    park(desk)
    top = 50 - rows
    assert status_says(desk, "Ln 50, Col 1"), "the double click did not reach line 50"
    code_error_line(desk, 50, top)
    # The double click left the focus in the list; a click in the code view takes it back.
    x, y = cell(50, 1, top)
    desk.click(x + 2, y + 6, ticks=2)
    desk.act(*chars("Q"), ticks=2)
    assert status_says(desk, "Ln 50, Col 2"), "Q did not reach the code"
    x, y = cell(50, 20, top)
    assert desk.pixel(x, y + 2) != ERROR, "the edit left the error line filled"
    desk.act(key(CTRL), *tap(KEY_Z), key(CTRL, False), ticks=2)
    desk.click(*cell(top + 1, 1, top), ticks=2)
    desk.act(*tap(75), *tap(75), ticks=2)
    assert first_line(desk, 1), "Page Up did not return to line 1"


def activate(desk, list_x, list_y):
    """Enter, then a double click, on the first row of the Output pane."""
    desk.click(list_x + 64, list_y + 8, ticks=2)
    desk.act(*tap(40), ticks=2)
    double_click(desk, list_x + 64, list_y + 8)
    park(desk)


def foreign_diag(desk, row_text, run=False):
    """With the caret on line 5, a diagnostic that names LIBC.O, or the Lisp error that has no line,
    does nothing when activated: the caret stays and no line is marked as the error's."""
    list_x, list_y, output_y, rows = output_geometry(desk)
    x, y = cell(5, 3)
    desk.click(x + 2, y + 6, ticks=2)
    assert status_says(desk, "Ln 5, Col 3")
    # Build only compiles; a Lisp game is compiled when it runs, so only Run shows its error.
    desk.act(*tap(F5), ticks=2) if run else desk.menu(BUILD, 1)
    desk.wait(lambda: desk.find(row_text, list_x, list_y, 1, 64), "the diagnostic " + row_text, ticks=600)
    activate(desk, list_x, list_y)
    assert status_says(desk, "Ln 5, Col 3"), "an activated foreign diagnostic moved the caret"
    x, y = cell(2, 20)
    assert desk.pixel(x, y + 2) != ERROR, "a foreign diagnostic marked a line"


def run_fails_to_output(desk):
    """With the Output pane hidden and an edit pending, F5 saves the edit and builds BROKEN's source,
    which fails: the pane comes back with the Build tab and the failure, the edit is saved, the game does not run and the display is not lent."""
    desk.menu(VIEW, 3)
    desk.step(6)
    desk.click(VIEW_X + GUTTER + 2, VIEW_Y + 6, ticks=2)
    desk.act(*chars("Q"), ticks=2)
    assert status_says(desk, "Col 2"), "Q did not reach the code"
    desk.act(*tap(F5), ticks=2)
    desk.wait(lambda: "CC" not in desk.tasks(), "the compiler to finish", ticks=60)
    desk.act(motion(900, 300), ticks=8)
    list_x, list_y, output_y, rows = output_geometry(desk)
    assert desk.find("Build", list_x - 18, output_y + 2, 64, 20), "the Build tab is not shown"
    assert desk.find("Build failed", list_x, list_y, 1, 128), "no Build failed after F5"
    # The edit was saved: the studio is not modified, so that the caller's Quit ends it without
    # the Save, Discard or Cancel prompt.
    desk.step(120)
    assert "PLAY" not in desk.tasks() and desk.m.tool("video_inspect")["width"] == 1024
