# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check that one key press never loses a child's work in Logo, full screen and in a window."""

from pathlib import Path
import subprocess

from logo import key
from logo_keys import EMPTY_PROMPT, PRESS, hint, run_all, shows
from logo_walk import (DOWN, DRAFT, ENTER, ESC, F2, F4, F5, FILE, LEFT, RIGHT, RUN, RUNNING, STOP, TAB,
                       UP, ctrl, press, typed)

HOME, PAGE_UP, DELETE, END, PAGE_DOWN = (key(scan) for scan in range(74, 79))
F1, F3 = key(58), key(60)
CANCEL = "Cancel changes nothing." + PRESS
SAVE = "Type a name   Enter: save   Esc: cancel"
OPEN = "Up, Down: choose   Enter: open   Esc: cancel"
EDITOR = "Type your program   F5: run   Esc: buttons"
BOOK = "Enter: try it   Arrows: turn   Esc: back   Tab: buttons"
SOLVED = "You did it!   Enter: go on   Tab: buttons"
REPLACE = "Replace the existing file?"
DISCARD = "Save failed. Leave unsaved work behind?"


def letters(text):
    return [0x07000000 | ord(c) for c in text]


def cancel_button(app):
    app.click(80, 220)


def prompt(app, text):
    """The draft, above the row of its cursor, and nothing after it."""
    shows(app, 32, 384, text, 0, 128, rows=(0, 14))


def name(app, text):
    shows(app, 20, 85, text, 0, 128)


def code(app, *lines):
    """The first lines of the editor. The cursor is at the end of the last one, past its text."""
    for row, line in enumerate(lines):
        if line:
            shows(app, 32, 64 + 16 * row, line, 0, 8 * len(line))


def saved(app, file):
    """What the disk image outside the guest holds."""
    for _ in range(20):
        if app.m.tool("disk.checkpoint")["checkpoint"] == "Saved":
            break
        app.m.step(5_000_000)
    else:
        raise AssertionError("the disk stays busy")
    copy = Path(f"{app.disk}.{file}")
    subprocess.run(["build/aevum-disk", app.disk, "get", "/WORK/LOGO/" + file, copy], check=True)
    return copy.read_bytes()


def write(app, text, file):
    """Replace the program and save it under this name."""
    app.send(events=F2)
    app.send(events=ctrl(4))
    app.send(text)
    app.send(events=ctrl(22))
    hint(app, SAVE)
    app.send("\x08" * 8 + file + "\n", clocks=30_000_000)
    hint(app, EMPTY_PROMPT)


def asks(app, events, question):
    app.send(events=events, clocks=25_000_000)
    hint(app, CANCEL)
    shows(app, 36, 112, question, 0, 8 * len(question))


def ways_out(app, events, question, back, unchanged):
    """Ask again and again. Enter, Esc, N and the Cancel button all return to the same screen."""
    for leave in (ENTER, ESC, letters("N"), letters("n"), None):
        asks(app, events, question)
        if leave:
            app.send(events=leave)
        else:
            cancel_button(app)
        hint(app, back)
        unchanged()


def enter_never_replaces(app):
    write(app, "FD 5", "TRIP")
    assert saved(app, "TRIP.LGO") == b"FD 5"
    write(app, "FD 50", "TRIPS")
    app.send(events=ctrl(22))
    app.send("\x08")
    ways_out(app, ENTER, REPLACE, SAVE, lambda: name(app, "TRIP"))
    asks(app, ENTER, REPLACE)
    for events in (HOME, letters("X"), letters("\t")):  # nothing takes the outline away
        app.send(events=events)
    press(app, ENTER, SAVE)
    name(app, "TRIP")
    assert saved(app, "TRIP.LGO") == b"FD 5"
    app.send(events=ESC)
    app.send("LT 9")
    app.send(events=ESC)
    hint(app, EMPTY_PROMPT)

    # The SAVE command asks from the paper.
    ways_out(app, letters('SAVE "TRIP\n'), REPLACE, EMPTY_PROMPT, lambda: prompt(app, ""))
    assert saved(app, "TRIP.LGO") == b"FD 5"


def chosen_answers_work(app):
    app.send(events=ctrl(22))
    app.send("\x08")
    asks(app, ENTER, REPLACE)
    press(app, TAB, "Save it under a new name." + PRESS)
    press(app, ENTER, SAVE)
    name(app, "TRIPS")
    app.send("2\n", clocks=30_000_000)
    hint(app, EMPTY_PROMPT)
    assert saved(app, "TRIPS2.LGO") == b"FD 50"
    app.send(events=ctrl(22))
    app.send("\x08\x08")
    asks(app, ENTER, REPLACE)
    app.send(events=TAB)
    press(app, TAB, "Replace writes over the file." + PRESS)
    app.send(events=ENTER, clocks=30_000_000)
    hint(app, EMPTY_PROMPT)
    assert saved(app, "TRIP.LGO") == b"FD 50"


def enter_never_replaces_a_picture(app):
    app.click(24, 12)
    app.click(240, 186)  # Save picture
    hint(app, SAVE)
    app.send(events=ENTER, clocks=30_000_000)
    hint(app, EMPTY_PROMPT)
    first = saved(app, "TRIP.PIC")
    app.send("FD 60\n", clocks=25_000_000)
    app.expect(240, 162, app.base)
    app.click(24, 12)
    app.click(240, 186)
    kind = "Picture only. No turtle or controls."

    def unchanged():
        name(app, "TRIP")
        shows(app, 16, 142, kind, 0, 8 * len(kind))
    ways_out(app, ENTER, REPLACE, SAVE, unchanged)
    assert saved(app, "TRIP.PIC") == first
    asks(app, ENTER, REPLACE)
    app.send(events=TAB)
    app.send(events=TAB)
    app.send(events=ENTER, clocks=30_000_000)
    hint(app, EMPTY_PROMPT)
    assert saved(app, "TRIP.PIC") != first


def enter_never_discards(app):
    """My work cannot be saved on this disk, so everything that would leave the picture asks."""
    write(app, "FD 5", "TRIP")
    write(app, "FD 50", "TRIPS")
    app.send("FD 60\n", clocks=25_000_000)
    app.expect(240, 162, app.base)
    app.send("LT 9")
    ways_out(app, ctrl(20), DISCARD, DRAFT, lambda: prompt(app, "LT 9"))
    app.expect(240, 162, app.base)

    app.click(24, 12)
    for downs, line in ((3, FILE[3]), (1, FILE[4])):  # New, Quit
        for _ in range(downs):
            app.send(events=DOWN)
        hint(app, line + PRESS)
        ways_out(app, ENTER, DISCARD, line + PRESS, lambda: None)
    app.send(events=ESC)
    prompt(app, "LT 9")
    app.expect(240, 162, app.base)

    app.send(events=F2)
    ways_out(app, ctrl(20), DISCARD, EDITOR, lambda: code(app, "FD 50"))
    app.send(events=F2)
    app.send(events=ESC)
    app.send(events=F4)
    history = "Up, Down: choose   Enter: keep it   Tab: buttons"
    ways_out(app, ctrl(20), DISCARD, history,
             lambda: shows(app, 20, 72, "FD 60", 0, 64, ink=10))
    app.send(events=ESC)
    app.send(events=F1)
    app.send(events=RIGHT)
    ways_out(app, ctrl(20), DISCARD, BOOK, lambda: shows(app, 48, 44, "Turn a corner", 0, 128))
    app.send(events=ESC)
    app.send(events=ctrl(22))
    app.send("2")
    ways_out(app, ctrl(20), DISCARD, SAVE, lambda: name(app, "TRIPS2"))
    app.send(events=ESC)


def enter_never_opens_over_work(app):
    app.send(events=ctrl(18))
    hint(app, OPEN)
    app.send(events=DOWN)

    def unchanged():
        name(app, "TRIPS")
        shows(app, 24, 148, "TRIPS", 0, 64, ink=10)  # still the chosen one
    ways_out(app, ENTER, DISCARD, OPEN, unchanged)
    app.send(events=ESC)
    ways_out(app, letters('LOAD "TRIP\n'), DISCARD, EMPTY_PROMPT, lambda: prompt(app, ""))
    app.expect(240, 162, app.base)


def second_shortcut_still_asks(app):
    asks(app, ctrl(20), DISCARD)
    asks(app, ctrl(20), DISCARD)
    press(app, ENTER, EMPTY_PROMPT)
    app.send(events=ctrl(22))
    app.send("\x08")
    asks(app, ENTER, REPLACE)
    asks(app, ctrl(20), DISCARD)
    press(app, ENTER, SAVE)
    name(app, "TRIP")
    app.send(events=ESC)
    app.click(24, 12)
    app.click(240, 226)  # New
    hint(app, CANCEL)
    app.send(events=TAB)
    press(app, TAB, "Discard throws your work away." + PRESS)
    press(app, ENTER, EMPTY_PROMPT)
    app.expect(240, 162, app.base + 7)
    shows(app, 12, 352, "Hello! Try FD 100 and press Enter.", 0, 320)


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
    app.send(events=ENTER, clocks=25_000_000)
    hint(app, EMPTY_PROMPT)
    app.send("FOREVER []\n")
    press(app, TAB, "Pause waits. F5 goes on." + PRESS)
    press(app, ESC, RUNNING)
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
        hint(app, BOOK)
        app.send(events=ENTER, clocks=25_000_000)
        hint(app, EMPTY_PROMPT)
        app.send(events=F1)
        hint(app, BOOK)
        app.send(events=page)
        if close:
            press(app, close, EMPTY_PROMPT)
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
    press(app, TAB, STOP + PRESS)
    down, character, up = ENTER
    app.send(events=[down])
    hint(app, STOP + PRESS)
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
    app.send(events=typed(40, "\n"), clocks=25_000_000)
    hint(app, EMPTY_PROMPT)
    app.expect(240, 192, app.base + 11)


TESTS = (
    (enter_never_replaces, chosen_answers_work, enter_never_replaces_a_picture),
    (escape_clears_first, f3_is_not_next, keep_takes_the_example),
    (delete_forward, moving_keys_return_to_typing, button_takes_the_whole_enter),
)
UNSAVED = ((enter_never_discards, enter_never_opens_over_work, second_shortcut_still_asks),)

if __name__ == "__main__":
    run_all(TESTS, UNSAVED)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
