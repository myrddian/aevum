# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check the keys that edit, clear and leave in Logo, full screen and in a window."""

from logo import key
from logo_keys import EDITOR, EMPTY_PROMPT, PRESS, STOPS, code, hint, letters, prompt, run_all, shows
from logo_walk import (DRAFT, ENTER, ESC, F2, F4, F5, FILE, LEFT, RIGHT, PAUSED, RUN, RUNNING, STOP, TAB,
                       UP, ctrl, press)

HOME, PAGE_UP, DELETE, END, PAGE_DOWN = (key(scan) for scan in range(74, 79))
F1, F3 = key(58), key(60)
BOOK = "Enter: try it   Arrows: turn   Esc: back   Tab: buttons"
SOLVED = "You did it!   Enter: go on   Tab: buttons"


def escape_clears_first(app):
    app.send(events=ctrl(23))
    app.send("FD 5")
    hint(app, DRAFT)
    press(app, ESC, EMPTY_PROMPT)
    prompt(app, "")
    app.expect(240, 132, app.base + 12)  # the dots of the challenge
    press(app, F2, EDITOR)
    app.send(events=ESC)
    press(app, ESC, EMPTY_PROMPT)
    app.expect(240, 132, app.base + 12)
    app.send(events=ESC)
    app.expect(240, 132, app.base + 7)

    app.send(events=F1)
    app.send(events=ENTER)
    app.send(events=ENTER, clocks=25_000_000)
    hint(app, EMPTY_PROMPT)
    app.send("FOREVER []\n")
    press(app, TAB, "Pause waits. F5 goes on." + STOPS)
    press(app, ESC, RUN + PRESS)
    press(app, ESC, DRAFT)
    prompt(app, "FOREVER []")
    press(app, ESC, EMPTY_PROMPT)
    prompt(app, "")
    shows(app, 244, 0, "Keep", 44, 124)  # still in the example
    app.send(events=ESC)
    shows(app, 416, 0, "Learn", 12, 64)


def f3_is_not_next(app):
    app.send(events=ctrl(23))
    app.send(events=F3)
    shows(app, 12, 368, "Type FD 60 and press Enter. Watch your turtle!", 0, 400)
    app.send("FD 60\n", clocks=25_000_000)
    hint(app, SOLVED)
    press(app, F3, SOLVED)
    app.expect(320, 132, app.base + 7)
    press(app, F2, EDITOR)
    app.send("FD 7")
    app.send(events=ctrl(4))
    app.send(events=F3)
    app.send("LT 9")  # in place of everything, which is still selected
    code(app, "LT 9")
    app.send(events=F2)
    hint(app, SOLVED)
    app.send(events=ENTER)
    app.expect(320, 132, app.base + 12)  # the corner of the second challenge
    app.send(events=ESC)


def delete_forward(app):
    app.send("FD 990")
    app.expect(329, 14, app.base + 11)  # saved
    for events in (LEFT, LEFT, DELETE):
        app.send(events=events)
    prompt(app, "FD 90")
    app.expect(329, 14, app.base + 10, tries=2)  # Delete counts as an edit
    app.expect(329, 14, app.base + 11)
    app.send(events=END)
    app.send(events=DELETE)
    app.expect(329, 14, app.base + 11, tries=1)
    prompt(app, "FD 90")
    app.send(events=ENTER, clocks=25_000_000)
    app.expect(240, 102, app.base + 11)
    app.send(events=ctrl(21))
    hint(app, EMPTY_PROMPT)


def moving_keys_return_to_typing(app):
    app.send("FD 5")
    for events, after in ((HOME, "FD 5"), (DELETE, "D 5"), (END, "D 5"), (PAGE_UP, "D 5"),
                          (PAGE_DOWN, "D 5")):
        press(app, TAB, RUN + PRESS)
        press(app, events, DRAFT)
        prompt(app, after)
    app.send("0")  # after End
    prompt(app, "D 50")
    app.send(events=ESC)
    app.click(24, 12)
    for events in (HOME, DELETE, END, PAGE_UP, PAGE_DOWN):
        press(app, events, FILE[0] + PRESS)
    press(app, ESC, EMPTY_PROMPT)
    app.send(events=F2)
    app.send("FD 5")
    app.send(events=ESC)
    press(app, HOME, EDITOR)
    app.expect(32, 70, app.base + 11)  # the cursor is at the start
    app.send(events=ctrl(4))
    app.send("\x08")
    app.send(events=F2)
    hint(app, EMPTY_PROMPT)


def keep_takes_the_example(app):
    """Browse to another page after opening the first example, close the Book, then Keep."""
    kept = []
    for page, close in ((RIGHT, F1), (RIGHT, ESC), (LEFT, letters("B")), (UP, None)):
        app.send(events=F1)
        press(app, ENTER, BOOK)
        shows(app, 48, 44, "Meet your turtle", 0, 160)
        app.send(events=ENTER, clocks=25_000_000)
        hint(app, EMPTY_PROMPT)
        app.send(events=F1)
        press(app, ENTER, BOOK)
        app.send(events=page)
        if close:
            press(app, close, "Examples are programs to try." + PRESS)
            press(app, F1, EMPTY_PROMPT)
        app.send(events=F4)
        hint(app, EDITOR)
        kept += ["FD 60", "BK 20", ""]
        code(app, *kept)
        shows(app, 416, 0, "Learn", 12, 64)


def button_takes_the_whole_enter(app):
    """A run ends between the key event of Enter on Stop and its character."""
    app.send("FD 50")
    app.send(events=F2)
    app.send(events=ctrl(4))
    app.send("WAIT 240")
    press(app, F5, RUNNING)
    app.send(events=TAB)
    app.send(events=TAB)
    press(app, TAB, STOP + STOPS)
    down, character, up = ENTER
    app.send(events=[down])
    hint(app, STOP + STOPS)
    for _ in range(4):
        app.m.step(40_000_000)
    hint(app, DRAFT)
    app.send(events=[character, up])
    prompt(app, "FD 50")
    app.expect(240, 162, app.base + 7)

    press(app, TAB, RUN + PRESS)
    app.send(events=[down, up])  # no character follows
    press(app, ESC, DRAFT)
    app.send(events=[character], clocks=25_000_000)
    hint(app, EMPTY_PROMPT)
    app.expect(240, 162, app.base)
    app.send("BK 50")
    app.send(events=ENTER, clocks=25_000_000)
    hint(app, EMPTY_PROMPT)
    app.expect(240, 192, app.base + 11)


def says_how_to_answer(app):
    """The hint while a program waits for an answer, also after a pause."""
    line, one_key = "Type your answer   Enter: done   Esc: stop", "Press one key   Esc: stop"
    for command, answer, shown, asked in (
            ("PRINT ASK [Name?]", "Ada", "Ada", line), ("PRINT READWORD", "Ada", "Ada", line),
            ("PRINT READLIST", "FD 5", "FD 5", line), ("PRINT READCHAR", "x", "x", one_key)):
        press(app, letters(command + "\n"), asked)
        press(app, F5, PAUSED)
        press(app, F5, asked)
        app.send(answer if asked == one_key else answer + "\n")
        hint(app, EMPTY_PROMPT)
        shows(app, 12, 368, shown, 0, 64)
        press(app, letters(command + "\n"), asked)
        press(app, ESC, DRAFT)
        press(app, ESC, EMPTY_PROMPT)
    press(app, letters("FOREVER []\n"), RUNNING)  # and only while it waits
    app.send(events=ESC)
    app.send(events=ESC)


TESTS = (
    (escape_clears_first, f3_is_not_next),
    (delete_forward, moving_keys_return_to_typing),
    (keep_takes_the_example,),
    (says_how_to_answer,),
    (button_takes_the_whole_enter,),
)

if __name__ == "__main__":
    run_all(TESTS)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
