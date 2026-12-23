# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check that one key press never loses a child's work in Logo, full screen and in a window."""

from pathlib import Path
import subprocess

from logo import key
from logo_keys import (EDITOR, EMPTY_PROMPT, PRESS, code, hint, letters, lose_my_work, prompt,
                       run_all, shows)
from logo_walk import (DOWN, DRAFT, ENTER, ESC, F2, F4, F6, FILE, PAUSED, RIGHT, TAB, ctrl, press)

F1, HOME = key(58), key(74)
CANCEL = "Cancel changes nothing." + PRESS
SAVE = "Type a name   Enter: save   Esc: cancel"
OPEN = "Up, Down: choose   Enter: open   Esc: cancel"
BOOK = "Enter: try it   Arrows: turn   Esc: back   Tab: buttons"
REPLACE = "Replace the existing file?"
DISCARD = "Save failed. Leave unsaved work behind?"
PICTURE = "Picture only. No turtle or controls."
PROGRAM = "Saves the editor's code."


def cancel_button(app):
    app.click(80, 220)


def name(app, text):
    shows(app, 20, 85, text, 0, 128)


def saved(app, file):
    """What the disk image outside the guest holds."""
    for _ in range(20):
        reply = app.m.request("tools/call", {"name": "disk.checkpoint", "arguments": {}})
        if reply["structuredContent"]["checkpoint"] == "Saved":  # a busy disk is an error to tool()
            break
        app.m.step(5_000_000)
    else:
        raise AssertionError("the disk stays busy")
    copy = Path(f"{app.disk}.{Path(file).name}")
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


def two_programs(app):
    """TRIP holds FD 5. The editor holds FD 50, which is saved as TRIPS."""
    write(app, "FD 5", "TRIP")
    write(app, "FD 50", "TRIPS")


def save_picture(app):
    app.click(24, 12)
    app.click(240, 186)
    hint(app, SAVE)
    shows(app, 16, 142, PICTURE, 0, 8 * len(PICTURE))


def two_pictures(app):
    """MYART holds clean paper. The paper has a line, and its Save picture screen is open."""
    save_picture(app)
    app.send(events=ENTER, clocks=30_000_000)
    hint(app, EMPTY_PROMPT)
    app.send("FD 60\n", clocks=25_000_000)
    app.expect(240, 162, app.base)
    save_picture(app)
    return saved(app, "MYART.PIC")


def change_trip(app):
    """TRIP holds FD 5. The editor holds FD 50, still under the name TRIP."""
    write(app, "FD 5", "TRIP")
    app.send(events=F2)
    app.send(events=ctrl(4))
    app.send("FD 50")
    press(app, F2, EMPTY_PROMPT)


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
    two_programs(app)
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
    two_programs(app)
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
    first = two_pictures(app)

    def unchanged():
        name(app, "MYART")
        shows(app, 16, 142, PICTURE, 0, 8 * len(PICTURE))
    ways_out(app, ENTER, REPLACE, SAVE, unchanged)
    assert saved(app, "MYART.PIC") == first
    asks(app, ENTER, REPLACE)
    app.send(events=TAB)
    app.send(events=TAB)
    app.send(events=ENTER, clocks=30_000_000)
    hint(app, EMPTY_PROMPT)
    assert saved(app, "MYART.PIC") != first


def save_as_keeps_the_kind(app):
    """Save as goes on saving a picture. From a question about leaving, it saves the program."""
    first = two_pictures(app)
    asks(app, ENTER, REPLACE)
    app.send(events=TAB)
    press(app, ENTER, SAVE)
    shows(app, 16, 142, PICTURE, 0, 8 * len(PICTURE))
    app.send("2\n", clocks=30_000_000)
    hint(app, EMPTY_PROMPT)
    assert saved(app, "MYART2.PIC") != first
    assert saved(app, "MYART.PIC") == first


def enter_never_discards(app):
    """My work cannot be saved on this disk, so everything that would leave the picture asks."""
    two_programs(app)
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
    history = "Up, Down: choose   Enter: keep   Esc: back   Tab: buttons"
    ways_out(app, ctrl(20), DISCARD, history,
             lambda: shows(app, 20, 72, "FD 60", 0, 64, ink=10))
    app.send(events=ESC)
    app.send(events=F1)
    asks(app, ctrl(20), DISCARD)
    press(app, ENTER, "Examples are programs to try." + PRESS)
    app.send(events=ENTER)
    app.send(events=RIGHT)
    ways_out(app, ctrl(20), DISCARD, BOOK, lambda: shows(app, 48, 44, "Turn a corner", 0, 128))
    app.send(events=ESC)
    app.send(events=ESC)
    app.send(events=ctrl(22))
    app.send("2")
    ways_out(app, ctrl(20), DISCARD, SAVE, lambda: name(app, "TRIPS2"))
    app.send(events=ESC)


def enter_never_opens_over_work(app):
    two_programs(app)
    app.send("FD 60\n", clocks=25_000_000)
    app.expect(240, 162, app.base)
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


def ignores_other_keys(app, button, question):
    """F1 to F9 and the Ctrl shortcuts belong to other screens. Ctrl+Q still quits, tested apart. The
    desktop takes F9 for itself."""
    keys = [key(scan) for scan in range(58, 66 if app.window else 67)]
    keys += [ctrl(scan) for scan in (4, 6, 10, 18, 21, 22, 23, 25, 27, 28, 29)]
    for events in keys + [key(225)[:1] + ctrl(22) + key(225)[1:]]:
        press(app, events, button)
        shows(app, 36, 112, question, 0, 8 * len(question))


def other_keys_do_not_answer(app):
    two_programs(app)
    app.send(events=ctrl(22))
    app.send("\x08")
    asks(app, ENTER, REPLACE)
    ignores_other_keys(app, CANCEL, REPLACE)
    press(app, ESC, SAVE)
    name(app, "TRIP")
    app.send(events=ESC)
    assert saved(app, "TRIP.LGO") == b"FD 5"


def second_shortcut_still_asks(app):
    two_programs(app)
    app.send("FD 60\n", clocks=25_000_000)
    app.expect(240, 162, app.base)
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


def discard_saves_the_program(app):
    """The same Save as after Ctrl+Q in a picture's question, which then asks about leaving."""
    two_pictures(app)
    asks(app, ENTER, REPLACE)
    asks(app, ctrl(20), DISCARD)
    press(app, letters("S"), SAVE)
    shows(app, 16, 142, PROGRAM, 0, 8 * len(PROGRAM))


def fails(app, command, reason):
    """Run a command that stays at the prompt after its error, then clear it."""
    app.send(command + "\n", clocks=30_000_000)
    shows(app, 12, 368, reason, 0, 400)
    press(app, ESC, EMPTY_PROMPT)


def stops(app, command, stop, error=False):
    """Step over SAVE or LOAD, which act when the run ends, but end the run another way."""
    app.send(command + ' "TRIP')
    press(app, F6, PAUSED)
    press(app, stop, DRAFT)
    press(app, ESC, EMPTY_PROMPT)
    if error:
        fails(app, "FOO", "I don't know FOO")
    app.send("RT 90\n", clocks=30_000_000)
    hint(app, EMPTY_PROMPT)
    assert saved(app, "TRIP.LGO") == b"FD 5"
    press(app, F2, EDITOR)
    code(app, "FD 50")
    press(app, F2, EMPTY_PROMPT)


def stopped_commands_never_act(app):
    change_trip(app)
    for command in ("SAVE", "LOAD"):
        for stop in (ESC, ctrl(21)):
            stops(app, command, stop)
        stops(app, command, ESC, error=True)
    fails(app, 'SAVE "TRIP FD 5', "Use SAVE or LOAD alone at the prompt.")
    app.send("RT 90\n", clocks=30_000_000)
    hint(app, EMPTY_PROMPT)
    assert saved(app, "TRIP.LGO") == b"FD 5"


def finished_commands_act(app):
    change_trip(app)
    for command, before, after in (("LOAD", EMPTY_PROMPT, EDITOR), ("SAVE", EDITOR, EMPTY_PROMPT)):
        if before == EDITOR:
            app.send(events=key(77))  # the cursor is on the first letter
            code(app, "FD 5")
            app.send(events=ctrl(4))
            app.send("FD 500")
            press(app, F2, EMPTY_PROMPT)
        app.send(command + ' "TRIP')
        press(app, F6, PAUSED)
        app.send(events=F6, clocks=30_000_000)
        hint(app, after)
    assert saved(app, "TRIP.LGO") == b"FD 500"


TESTS = (
    (enter_never_replaces,),
    (chosen_answers_work,),
    (other_keys_do_not_answer,),
    (enter_never_replaces_a_picture,),
    (save_as_keeps_the_kind,),
    (stopped_commands_never_act,),
    (finished_commands_act,),
)
UNSAVED = (
    (enter_never_discards,),
    (enter_never_opens_over_work,),
    (second_shortcut_still_asks,),
    (discard_saves_the_program,),
)

if __name__ == "__main__":
    run_all(TESTS, [(lose_my_work, tests) for tests in UNSAVED])

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
