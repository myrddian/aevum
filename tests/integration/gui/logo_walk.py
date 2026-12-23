# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Move the outline over the buttons of every Logo screen, full screen and in a window."""

from logo import key
from logo_keys import EDITOR, EMPTY_PROMPT, PRESS, STOPS, hint, outlined, run_all, shows


def typed(scan, character):
    """A key that reaches Logo as a key and as a character, like Enter on every host."""
    down, up = key(scan)
    return [down, 0x07000000 | ord(character), up]


def ctrl(scan):
    return key(224)[:1] + key(scan) + key(224)[1:]


def shifted(events):
    return key(225)[:1] + events + key(225)[1:]


ENTER = typed(40, "\n")
ESC = key(41)
TAB = typed(43, "\t")
RIGHT, LEFT, DOWN, UP = key(79), key(80), key(81), key(82)
F2, F4, F5, F6, F8 = key(59), key(61), key(62), key(63), key(65)

DRAFT = "Enter: draw it   Esc: clear line   Tab: buttons"
RUNNING = "F5: pause   F6: one step   Esc: stop"
PAUSED = "F6: next step   F5: keep going   Esc: stop"

RUN = "Run draws your program."
PAUSE = "Pause waits. F5 goes on."
STEP = "Step does one thing at a time."
STOP = "Stop ends your program."
RESET = "Reset gives you clean paper."
SPEED = "Speed: slow or fast turtle."
BOOK = "Book shows you what to try."
INSPECT = "Inspect shows the turtle."
TO_DRAWING = "Back goes to your drawing."
LEARN = "Learn gives you a challenge."
BARS = [RUN, STEP, RESET, SPEED, "File saves and opens work.", BOOK, "Editor is for long programs.",
        "History shows what you typed.", INSPECT, "My work has your pictures.", LEARN]
LEARN_BARS = [RUN, STEP, SPEED, TO_DRAWING, "Hint helps you solve it.", "Retry gives you clean paper.",
              "Editor is for long programs."]
EXAMPLE_BARS = [RUN, STEP, RESET, SPEED, TO_DRAWING, BOOK, "Editor shows the program.",
                "Keep saves it in your program.", INSPECT]
FILE = ["Save your program to the disk.", "Open a program you saved.", "Save your drawing to the disk.",
        "Start again with clean paper.", "Quit closes Logo.", TO_DRAWING]
QUESTION = ["Cancel changes nothing.", "Save it under a new name.", "Replace writes over the file."]


def press(app, events, line):
    app.send(events=events)
    hint(app, line)


def walk(app, buttons, enter=TAB, keys=PRESS):
    """Reach these buttons and no others, in this order, with each of the keys that move."""
    if enter:
        app.send(events=enter)
    hint(app, buttons[0] + keys)
    for line in buttons[1:]:
        press(app, TAB, line + keys)
    for events, line in ((TAB, 0), (shifted(TAB), -1), (LEFT, -2), (RIGHT, -1), (DOWN, 0), (UP, -1)):
        press(app, events, buttons[line] + keys)


def walk_screen(app, main, buttons):
    """The same from a main area, which Esc returns to. Shift+Tab shows it is the same screen."""
    hint(app, main)
    walk(app, buttons)
    press(app, ESC, main)
    press(app, shifted(TAB), buttons[-1] + PRESS)
    press(app, ESC, main)


def walks_own_work(app):
    walk_screen(app, EMPTY_PROMPT, BARS)
    app.send(events=F2)
    hint(app, EDITOR)
    walk(app, BARS, enter=ESC)
    press(app, ESC, EMPTY_PROMPT)


def walks_files(app):
    app.click(24, 12)
    walk(app, FILE + BARS, enter=None)
    press(app, ESC, EMPTY_PROMPT)
    app.send(events=ctrl(22))
    walk_screen(app, "Type a name   Enter: save   Esc: cancel", ["Save with this name."] + BARS)
    app.send(events=ESC)
    app.send(events=ctrl(18))
    walk_screen(app, "Type a name   Enter: open   Esc: cancel", ["Open the program you named."] + BARS)
    app.send(events=ESC)

    app.send(events=F4)
    walk_screen(app, "Nothing typed yet.   Esc: back   Tab: buttons", BARS)
    press(app, ESC, EMPTY_PROMPT)


def walks_history_and_pictures(app):
    app.send("FD 5\n", clocks=25_000_000)
    app.send(events=F4)
    walk_screen(app, "Up, Down: choose   Enter: keep   Esc: back   Tab: buttons",
                ["Keep every line you typed."] + BARS)
    app.send(events=ESC)
    main = "Arrows: choose   Enter: open   Tab: buttons"
    pictures = ["New gives you a blank picture.", "Copy the one you are drawing.", TO_DRAWING]
    app.send(events=ctrl(10), clocks=25_000_000)
    walk_screen(app, main, pictures + BARS)
    press(app, ESC, EMPTY_PROMPT)
    for _ in range(6):
        app.send(events=shifted(ctrl(22)), clocks=30_000_000)
        shows(app, 12, 368, "Copy saved. You are working on the copy.", 0, 320)
    app.send(events=ctrl(10), clocks=25_000_000)
    walk_screen(app, main, ["Prev shows older pictures."] + pictures
                + ["Next shows more pictures."] + BARS)
    app.expect(9, 120, app.base + 12)  # the first picture is chosen
    app.expect(169, 120, app.base + 13)
    app.send(events=shifted(TAB))
    for _ in range(len(BARS)):
        app.send(events=LEFT)
    press(app, ENTER, "Next shows more pictures." + PRESS)
    shows(app, 388, 42, "2", 0, 8)
    app.expect(9, 120, app.base + 12)
    app.expect(169, 120, app.base + 1)  # one picture on the second page


def walks_practice(app):
    app.send(events=ctrl(23))
    walk_screen(app, EMPTY_PROMPT, LEARN_BARS)
    app.send("FD 60\n", clocks=25_000_000)
    walk_screen(app, "You did it!   Enter: go on   Tab: buttons",
                LEARN_BARS + ["Next goes to a new challenge."])
    app.send(events=ESC)
    app.send(events=key(58))
    app.send(events=ENTER)
    app.send(events=ENTER, clocks=25_000_000)
    walk_screen(app, EMPTY_PROMPT, EXAMPLE_BARS)
    app.send(events=ESC)


def walks_runs(app):
    app.send("FOREVER []\n")
    hint(app, RUNNING)
    walk(app, [PAUSE, STEP, STOP, RESET, SPEED], keys=STOPS)
    press(app, F5, SPEED + STOPS)
    app.send(events=TAB)
    walk(app, [RUN, STEP, STOP, RESET, SPEED, "Paper hides the watch panel."], keys=STOPS)
    press(app, ENTER, "Watch shows names and values." + STOPS)
    press(app, ESC, DRAFT)  # stopped, and Watch went away with the run
    app.send(events=ENTER)
    press(app, F5, PAUSED)
    press(app, shifted(TAB), "Paper hides the watch panel." + STOPS)
    press(app, ESC, DRAFT)
    press(app, ESC, EMPTY_PROMPT)


def walks_question(app):
    app.send(events=F2)
    app.send("FD 5")
    for name in ("A\n", "B\n"):
        app.send(events=ctrl(22))
        app.send(name, clocks=30_000_000)
        hint(app, EMPTY_PROMPT)
    app.send(events=ctrl(22))
    app.send("\x08\n", clocks=25_000_000)
    walk(app, QUESTION, enter=None)
    outlined(app, 336, 208, 128, 26, "Replace")
    app.send(events=ESC)
    app.send(events=ctrl(18))
    hint(app, "Up, Down: choose   Enter: open   Esc: cancel")
    app.send(events=ESC)


TESTS = (
    (walks_own_work,),
    (walks_files,),
    (walks_history_and_pictures,),
    (walks_practice, walks_runs, walks_question),
)

if __name__ == "__main__":
    run_all(TESTS)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
