# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Move the outline over the buttons of every Logo screen, full screen and in a window."""

from logo import key
from logo_keys import EMPTY_PROMPT, PRESS, hint, outlined, run_all, shows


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
CLOSE = "Back closes this page."
LEARN = "Learn gives you a challenge."
BARS = [RUN, STEP, RESET, SPEED, "File saves and opens work.", BOOK, "Editor is for long programs.",
        "History shows what you typed.", INSPECT, "My work has your pictures.", LEARN]
LEARN_BARS = [RUN, STEP, SPEED, TO_DRAWING, "Hint helps you solve it.", "Retry gives you clean paper.",
              "Editor is for long programs."]
EXAMPLE_BARS = [RUN, STEP, RESET, SPEED, TO_DRAWING, BOOK, "Editor shows the program.",
                "Keep saves it in your program.", INSPECT]
PAGE = ["Prev goes back a page.", "Next turns the page."]
FILE = ["Save your program to the disk.", "Open a program you saved.", "Save your drawing to the disk.",
        "Start again with clean paper.", "Quit closes Logo.", TO_DRAWING]
QUESTION = ["Cancel changes nothing.", "Save it under a new name.", "Replace writes over the file."]


def press(app, events, line):
    app.send(events=events)
    hint(app, line)


def walk(app, buttons, enter=TAB):
    """Reach these buttons and no others, in this order, with each of the keys that move."""
    if enter:
        app.send(events=enter)
    hint(app, buttons[0] + PRESS)
    for line in buttons[1:]:
        press(app, TAB, line + PRESS)
    for events, line in ((TAB, 0), (shifted(TAB), -1), (LEFT, -2), (RIGHT, -1), (DOWN, 0), (UP, -1)):
        press(app, events, buttons[line] + PRESS)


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
    hint(app, "Type your program   F5: run   Esc: buttons")
    walk(app, BARS, enter=ESC)
    press(app, ESC, EMPTY_PROMPT)

    app.send(events=key(58))
    walk_screen(app, "Enter: try it   Arrows: turn   Esc: back   Tab: buttons",
                PAGE + ["Try it runs this example.", "Edit lets you change it.",
                        "Keep saves it in your program.", CLOSE] + BARS)
    app.send(events=LEFT)
    walk_screen(app, "Left, Right: turn page   Esc: back   Tab: buttons", PAGE + [CLOSE] + BARS)
    press(app, ESC, EMPTY_PROMPT)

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
    walk_screen(app, "Up, Down: choose   Enter: keep it   Tab: buttons",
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
    app.send(events=ENTER, clocks=25_000_000)
    walk_screen(app, EMPTY_PROMPT, EXAMPLE_BARS)
    app.send(events=ESC)


def walks_runs(app):
    app.send("FOREVER []\n")
    walk_screen(app, RUNNING, [PAUSE, STEP, STOP, RESET, SPEED])
    app.send(events=F5)
    paused = [RUN, STEP, STOP, RESET, SPEED]
    walk_screen(app, PAUSED, paused + ["Paper hides the watch panel."])
    app.send(events=shifted(TAB))
    press(app, ENTER, "Watch shows names and values." + PRESS)
    app.send(events=ESC)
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


def slider(app, place):
    app.expect(350 + 22 * place, 420, app.base + 10)


def enter_presses_once(app):
    app.send("FD 5")
    app.send(events=TAB)
    for line in (STEP, RESET, SPEED):
        press(app, TAB, line + PRESS)
    slider(app, 1)
    press(app, ENTER, SPEED + PRESS)
    slider(app, 2)
    shows(app, 32, 384, "FD 5", 0, 32)  # Enter did not reach the prompt
    app.send(events=F8)
    slider(app, 0)
    for x, place in ((470, 2), (310, 0), (390, 1)):
        app.click(x, 430)
        slider(app, place)
        hint(app, DRAFT)
    press(app, ESC, EMPTY_PROMPT)


def letter_returns_to_typing(app):
    press(app, TAB, RUN + PRESS)
    app.send("FD 5")
    hint(app, DRAFT)
    shows(app, 32, 384, "FD 5", 0, 32)
    app.send(events=ESC)
    app.send("PRINT ASK [Name?]\n")
    press(app, TAB, PAUSE + PRESS)
    app.send("Ada")
    hint(app, RUNNING)
    shows(app, 32, 384, "Ada", 0, 24)
    app.send(events=ENTER)
    hint(app, EMPTY_PROMPT)
    shows(app, 12, 368, "Ada", 0, 64)


def outline_survives_a_run(app):
    app.send("FOREVER []")
    press(app, TAB, RUN + PRESS)
    press(app, ENTER, PAUSE + PRESS)
    press(app, ENTER, RUN + PRESS)
    press(app, F5, PAUSE + PRESS)
    app.send(events=TAB)
    press(app, TAB, STOP + PRESS)
    outlined(app, 156, 416, 64, 32, "Stop", "Esc")
    press(app, ESC, RUNNING)
    app.send(events=TAB)
    app.send(events=TAB)
    press(app, TAB, STOP + PRESS)
    press(app, ENTER, DRAFT)  # nothing is left to stop
    press(app, F5, RUNNING)  # and Stop is not outlined again
    press(app, ESC, DRAFT)

    press(app, shifted(TAB), LEARN + PRESS)
    press(app, F5, RUNNING)
    press(app, ESC, DRAFT)
    press(app, ESC, EMPTY_PROMPT)

    app.send(events=F2)
    app.send("WAIT 240", ctrl(4))  # in place of what the editor holds
    press(app, ESC, RUN + PRESS)
    press(app, ESC, EMPTY_PROMPT)
    app.send(events=F5)
    app.send(events=TAB)
    app.send(events=TAB)
    press(app, TAB, STOP + PRESS)
    for _ in range(4):
        app.m.step(40_000_000)
    hint(app, EMPTY_PROMPT)
    press(app, F5, RUNNING)  # the outline is not waiting for the next run
    press(app, ESC, EMPTY_PROMPT)
    app.send("FD 5")
    press(app, TAB, RUN + PRESS)
    app.send(events=ENTER, clocks=25_000_000)
    hint(app, RUN + PRESS)
    shows(app, 32, 384, "", 0, 64, rows=(0, 14))  # the line above the cursor is empty
    press(app, ESC, EMPTY_PROMPT)


def editor_tab_does_not_indent(app):
    app.send(events=F2)
    app.send("FD 10")
    app.expect(72, 70, app.base + 11)  # the cursor
    press(app, ESC, RUN + PRESS)
    press(app, TAB, STEP + PRESS)
    press(app, RIGHT, RESET + PRESS)
    app.expect(72, 70, app.base + 11)
    app.send("0")
    hint(app, "Type your program   F5: run   Esc: buttons")
    app.expect(80, 70, app.base + 11)
    for events, x in ((key(43), 96),  # a Tab for the program, as the desktop sends it
                      (TAB, 112),  # from a host that also sends the character
                      (shifted(key(43)), 112), (shifted(TAB), 112), (TAB[1:2], 112)):
        app.send(events=events)
        app.expect(x, 70, app.base + 11)
    press(app, ESC, RUN + PRESS)
    press(app, ESC, EMPTY_PROMPT)


def mouse_uses_the_same_list(app):
    press(app, TAB, RUN + PRESS)
    app.click(240, 300)
    hint(app, EMPTY_PROMPT)
    greeting = "Step grows a spiral. Learn gives you a challenge."
    for x in (188, 226):  # Stop has nothing to stop, and the gap beside Reset
        app.click(x, 430)
        shows(app, 12, 368, greeting, 0, 400)
    app.click(24, 12)
    app.click(240, 280)  # between Quit and Back, where the menu keeps its outline
    hint(app, FILE[0] + PRESS)
    app.click(240, 146)
    hint(app, "Type a name   Enter: open   Esc: cancel")
    app.send(events=ESC)
    app.send("FOREVER []\n")
    app.click(138, 12)  # Editor
    app.click(24, 12)  # File
    hint(app, RUNNING)
    app.click(188, 430)
    hint(app, DRAFT)
    app.send(events=ESC)

    app.send(events=ctrl(23))
    app.send("FD 20\n", clocks=25_000_000)
    app.expect(240, 188, app.base)
    app.click(262, 430)  # Reset is not here
    app.click(424, 12)  # nor is Next
    app.expect(240, 188, app.base)
    shows(app, 12, 368, "A little farther! Try FD 40", 0, 280)
    app.send("LT 9")
    app.send(events=ctrl(21))
    shows(app, 12, 368, "Fresh paper. Up recalls your last command.", 0, 400)
    hint(app, EMPTY_PROMPT)  # Retry also clears the line
    app.send(events=ESC)


TESTS = (
    (walks_own_work,),
    (walks_history_and_pictures,),
    (walks_practice, walks_runs, walks_question),
    (mouse_uses_the_same_list, enter_presses_once, letter_returns_to_typing,
     editor_tab_does_not_indent, outline_survives_a_run),
)

if __name__ == "__main__":
    run_all(TESTS)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
