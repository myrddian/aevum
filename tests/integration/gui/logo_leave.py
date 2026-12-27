# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Leave an example that was changed in Logo. Nothing may take the change away without asking."""

from pathlib import Path
import subprocess

from logo import key
from logo_keys import EDITOR, EMPTY_PROMPT, PRESS, code, hint, letters, prompt, run_all, shows
from logo_manual import F1, SAMPLE, open_manual, page
from logo_safe import CANCEL, OPEN, SAVE, asks, ignores_other_keys, saved, ways_out
from logo_tries import own_work
from logo_walk import DRAFT, ENTER, ESC, F2, F4, F5, RIGHT, TAB, ctrl, press, walk

END = key(77)
KEEP = "Keep your changed example?"
QUESTION = ["Cancel changes nothing.", "Keep saves it in your program.", "Discard drops your changes."]
KEPT = "Kept in your program. Press F2 to see it."
CTRL_Q = ctrl(20)
FULL = b"; full\n" * 4680  # 32,760 of the 32,768 bytes that a program can have


def another_example_is_refused(app):
    own_work(app)
    open_manual(app, 1)
    app.send(events=ENTER, clocks=25_000_000)
    hint(app, EMPTY_PROMPT)
    app.send(events=F2)
    app.send(events=key(77))
    code(app, "FD 100")
    app.send("0")
    app.send(events=F2)
    app.send(events=F1)
    app.send(events=RIGHT)
    app.send(events=ENTER)
    app.send(events=ENTER)
    app.send(events=RIGHT)
    page(app, 1, 1)
    app.send(events=ENTER)
    shows(app, 12, 368, "Keep your edited example first, or go Back.", 0, 400)
    page(app, 1, 1)
    app.send(events=F1)
    app.send(events=ENTER)
    app.send(events=ENTER)  # nor for an example of the Book
    shows(app, 12, 368, "Keep your edited example first, or go Back.", 0, 400)
    app.send("k")
    shows(app, 12, 368, "Keep your edited example first, or go Back.", 0, 400)
    app.send(events=F4)
    hint(app, EDITOR)
    code(app, "LT 9", "FD 1000")
    app.send(events=F2)
    prompt(app, "BK 7")
    app.expect(270, 192, app.base)
    shows(app, 416, 0, "Learn", 12, 64)


def open_book_example(app, first):
    app.send(events=F1)
    app.send(events=ENTER)
    app.send(events=ENTER, clocks=25_000_000)
    hint(app, EMPTY_PROMPT)


def open_manual_example(app, first):
    open_manual(app, 1 if first else None)
    if not first:
        app.send(events=ENTER)  # the page that was open last
    hint(app, SAMPLE)
    app.send(events=ENTER, clocks=25_000_000)
    hint(app, EMPTY_PROMPT)


def at_drawing(app):
    hint(app, DRAFT)
    prompt(app, "BK 7")
    shows(app, 416, 0, "Learn", 12, 64)


def at_manual(app):
    hint(app, SAMPLE)
    page(app, 1, 0)


# How to open the example, its program with a 0 more, and where it goes back to.
BOOK = (open_book_example, ["FD 600", "BK 20", ""], "Back goes to your drawing.", at_drawing)
MANUAL = (open_manual_example, ["FD 1000", ""], "Back goes to the manual.", at_manual)


def change(app, lines):
    app.send(events=F2)
    app.send(events=END)
    app.send("0")
    code(app, lines[0])
    press(app, F2, EMPTY_PROMPT)


def leaves(name, leave, example):
    """A test that leaves a changed example in one way, None for the Back button in the top bar, and
    gives each of the three answers."""
    open_it, lines, back, at_place = example

    def test(app):
        own_work(app)
        kept = ["LT 9"]
        for keep in (False, True):
            open_it(app, not keep)
            change(app, lines)
            way, stays = leave or ENTER, EMPTY_PROMPT if leave else back + PRESS
            if not leave:
                for _ in range(5):
                    app.send(events=TAB)
                hint(app, stays)  # and the outline is there again after each Cancel
            if keep:
                asks(app, way, KEEP)
                press(app, ENTER, stays)
            else:
                ways_out(app, way, KEEP, stays, lambda: None)
            press(app, F2, EDITOR)
            app.send(events=END)
            code(app, lines[0])
            press(app, F2, EMPTY_PROMPT)
            if not leave:
                for _ in range(5):
                    app.send(events=TAB)
            asks(app, way, KEEP)
            if keep:
                app.send(events=letters("K"), clocks=25_000_000)
                shows(app, 12, 368, KEPT, 0, 400)
                kept += lines
            else:
                app.send(events=TAB)
                press(app, TAB, QUESTION[2] + PRESS)
                app.send(events=ENTER, clocks=25_000_000)
            at_place(app)
            press(app, F2, EDITOR)
            app.send(events=ctrl(4))  # select it all, and then only its end
            app.send(events=END)
            code(app, *kept)
            press(app, F2, DRAFT)
            prompt(app, "BK 7")
            app.expect(270, 192, app.base)
    test.__name__ = name
    return test


def changes_example(app):
    app.send(events=F1)
    app.send(events=ENTER)
    app.send(events=ENTER, clocks=25_000_000)
    hint(app, EMPTY_PROMPT)
    app.send(events=F2)
    app.send(events=END)
    app.send("0")


def asks_from_every_screen(app):
    changes_example(app)
    ways_out(app, CTRL_Q, KEEP, EDITOR, lambda: code(app, "FD 600"))
    press(app, F2, EMPTY_PROMPT)
    for scan in (23, 10, 18, 22):  # Learn, My work, Open and Save wait for the child's own paper
        press(app, ctrl(scan), EMPTY_PROMPT)
        shows(app, 244, 0, "Keep", 44, 124)
    app.send("FD 9")  # Esc clears the line first
    press(app, ESC, EMPTY_PROMPT)
    app.send(events=F1)
    ways_out(app, CTRL_Q, KEEP, "Examples are programs to try." + PRESS, lambda: None)
    app.send(events=ENTER)
    ways_out(app, CTRL_Q, KEEP, SAMPLE, lambda: shows(app, 48, 44, "Meet your turtle", 0, 160))
    press(app, ESC, "Examples are programs to try." + PRESS)
    press(app, ESC, EMPTY_PROMPT)

    asks(app, ESC, KEEP)
    walk(app, QUESTION, enter=None)
    for events in (letters("S"), letters("X"), key(74)):  # none of these is an answer
        press(app, events, QUESTION[2] + PRESS)
    asks(app, CTRL_Q, KEEP)  # asked again, it still goes back to the example
    press(app, ENTER, EMPTY_PROMPT)
    asks(app, ESC, KEEP)
    ignores_other_keys(app, CANCEL, KEEP)  # nor F4, which is Keep only outside the question
    press(app, letters("K"), EMPTY_PROMPT)
    shows(app, 12, 368, KEPT, 0, 400)


def works_as_the_manual_says(app):
    """The page Change a program, one step after another."""
    open_manual(app, 0)
    for _ in range(8):
        app.send(events=RIGHT)
    page(app, 0, 8)
    app.send(events=ENTER, clocks=50_000_000)
    for _ in range(3):
        app.m.step(50_000_000)
    hint(app, EMPTY_PROMPT)
    app.expect(270, 132, app.base)
    app.send(events=F2)
    for _ in range(4):
        app.send(events=RIGHT * 5)
    app.send(events=RIGHT)
    app.send("\x08\x08120")
    press(app, ctrl(21), EMPTY_PROMPT)
    app.send(events=F5, clocks=50_000_000)
    for _ in range(3):
        app.m.step(50_000_000)
    hint(app, EMPTY_PROMPT)
    app.expect(240, 150, app.base)
    app.expect(270, 132, app.base + 7)  # the square is gone
    asks(app, ESC, KEEP)
    app.send(events=letters("K"), clocks=25_000_000)
    hint(app, SAMPLE)
    page(app, 0, 8)


def fill_program(disk):
    copy = Path(f"{disk}.full")
    copy.write_bytes(FULL)
    for args in (("mkdir", "/WORK/LOGO"), ("write", copy, "/WORK/LOGO/FULL.LGO")):
        subprocess.run(["build/aevum-disk", disk, *args], check=True)


def full_program_refuses_keep(app):
    """Keep has no room for the changed example. It stays open, and the child's program as it was."""
    press(app, ctrl(18), OPEN)
    app.send(events=ENTER, clocks=25_000_000)
    hint(app, EDITOR)
    app.send(";")  # so that the program differs from its file until it is saved again
    press(app, F2, EMPTY_PROMPT)
    changes_example(app)
    press(app, F2, EMPTY_PROMPT)
    for answer in (letters("K"), TAB + ENTER):
        asks(app, ESC, KEEP)
        press(app, answer, EMPTY_PROMPT)
        shows(app, 12, 368, "No space to keep this.", 0, 400)
        shows(app, 244, 0, "Keep", 44, 124)  # still the example, with its change
        press(app, F2, EDITOR)
        app.send(events=END)
        code(app, "FD 600", "BK 20")
        press(app, F2, EMPTY_PROMPT)
    asks(app, ESC, KEEP)
    app.send(events=TAB + TAB)
    press(app, ENTER, EMPTY_PROMPT)
    shows(app, 416, 0, "Learn", 12, 64)
    press(app, ctrl(22), SAVE)
    app.send(events=ENTER, clocks=30_000_000)
    hint(app, EMPTY_PROMPT)
    assert saved(app, "FULL.LGO") == b";" + FULL


def closed_window_keeps_the_change(app):
    """The desktop closes Logo's window without asking it, so the change goes to a recovery file."""
    changes_example(app)
    app.click(476, -8)
    for _ in range(4):
        app.m.step(50_000_000)
    assert not any(task["name"] == "LOGO" for task in app.m.tool("task_list")["tasks"])
    assert saved(app, "RECOVER1.LGO") == b"FD 600\nBK 20\n"


TESTS = (
    (another_example_is_refused,),
    (asks_from_every_screen,),
    (works_as_the_manual_says,),
    (leaves("esc_leaves_book_example", ESC, BOOK),),
    (leaves("back_leaves_book_example", None, BOOK),),
    (leaves("ctrl_q_leaves_book_example", CTRL_Q, BOOK),),
    (leaves("esc_leaves_manual_example", ESC, MANUAL),),
    (leaves("back_leaves_manual_example", None, MANUAL),),
    (leaves("ctrl_q_leaves_manual_example", CTRL_Q, MANUAL),),
)

if __name__ == "__main__":
    run_all(TESTS, ((fill_program, (full_program_refuses_keep,)),),
            desktop=((closed_window_keeps_the_change,),))

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
