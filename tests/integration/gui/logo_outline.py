# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Press Logo's outlined buttons with Enter, letters and the mouse, full screen and in a window."""

from logo import key
from logo_keys import EDITOR, EMPTY_PROMPT, PRESS, STOPS, hint, outlined, run_all, shows
from logo_walk import (DRAFT, ENTER, ESC, F2, F5, F8, FILE, LEARN, PAUSE, RESET, RIGHT, RUN,
                       RUNNING, SPEED, STEP, STOP, TAB, ctrl, press, shifted)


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
    press(app, TAB, PAUSE + STOPS)
    app.send("Ada")
    hint(app, "Type your answer   Enter: done   Esc: stop")
    shows(app, 32, 384, "Ada", 0, 24)
    app.send(events=ENTER)
    hint(app, EMPTY_PROMPT)
    shows(app, 12, 368, "Ada", 0, 64)


def outline_survives_a_run(app):
    app.send("FOREVER []")
    press(app, TAB, RUN + PRESS)
    press(app, ENTER, PAUSE + STOPS)
    press(app, ENTER, RUN + STOPS)
    press(app, F5, PAUSE + STOPS)
    app.send(events=TAB)
    press(app, TAB, STOP + STOPS)
    outlined(app, 156, 416, 64, 32, "Stop", "Esc")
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
    press(app, TAB, STOP + STOPS)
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


def escape_stops_with_an_outline(app):
    """Esc ends the run first, whichever button is outlined, and only then leaves the buttons."""
    app.send("FOREVER []")
    for pause in (False, True):
        for button, after in ((PAUSE, RUN + PRESS), (STEP, STEP + PRESS), (STOP, DRAFT)):
            press(app, F5, RUNNING)
            for line in (PAUSE, STEP, STOP):
                press(app, TAB, line + STOPS)
                if line == button:
                    break
            if pause:
                press(app, F5, (RUN if button == PAUSE else button) + STOPS)
            press(app, ESC, after)
            shows(app, 12, 368, "Stopped. Your drawing is safe.", 0, 400)
            shows(app, 156, 416, "", 0, 64)  # Stop has gone, so nothing runs
            if after != DRAFT:
                press(app, ESC, DRAFT)
            shows(app, 32, 384, "FOREVER []", 0, 88, rows=(0, 14))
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
    hint(app, EDITOR)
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
    (mouse_uses_the_same_list, enter_presses_once, letter_returns_to_typing),
    (editor_tab_does_not_indent, outline_survives_a_run, escape_stops_with_an_outline),
)

if __name__ == "__main__":
    run_all(TESTS)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
