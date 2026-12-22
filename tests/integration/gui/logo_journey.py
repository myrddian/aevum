# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Use Logo from its start to its end without a mouse, doing only what the screen and manual say.
Of the key tests this one also runs on the V2 hardware's own display."""

from logo import Logo, key
from logo_keys import EDITOR, EMPTY_PROMPT, FONT, PRESS, hint, letters, pixels, run_all, shows
from logo_manual import CHAPTERS, SAMPLE, SHELF, page
from logo_safe import SAVE, name, saved
from logo_walk import ENTER, ESC, FILE, LEARN, RIGHT, TAB

F1, F5, F10 = key(58), key(62), key(67)
GLYPHS = {FONT[16 * c:16 * c + 16]: chr(c) for c in range(32, 127)}
MY_WORK = "My work has your pictures."
FILE_MENU = "File saves and opens work."
PROGRAM = "REPEAT 4 [FD 60 RT 90]"


def keyboard_only(machine):
    """From here on this machine takes keys and characters, and nothing from a mouse."""
    tool = machine.tool

    def keys(tool_name, **arguments):
        for event in arguments.get("events", ()):
            assert event >> 24 in (1, 7), ("not from the keyboard", hex(event))
        return tool(tool_name, **arguments)
    machine.tool = keys


def refuses_mouse(app):
    try:
        app.click(240, 192)
    except AssertionError:
        return
    raise AssertionError("this journey could use the mouse")


def read_hint(app, before=None):
    """The hint line as the child reads it, once it is not the one from before."""
    for _ in range(20):
        rows = pixels(app, 12, 400, 464)
        line = ""
        for left in range(0, 464, 8):
            glyph = bytes(sum((row[left + bit] != rows[0][0]) << 7 - bit for bit in range(8))
                          for row in rows)
            line += GLYPHS.get(glyph, "\0")
        line = line.rstrip()
        if line and "\0" not in line and line != before:
            return line
        app.m.step(5_000_000)
    raise AssertionError(("the hint line stays", before))


def follow(app, advice, events=(), text="", clocks=25_000_000):
    """Press what the hint line says now."""
    line = read_hint(app)
    assert advice in line, (advice, "is not on the screen", line)
    app.send(text, events, clocks)


def find(app, button):
    """Press Tab until the hint line describes this button, at most once past every button. The hint
    of the screen must be there already."""
    seen = [read_hint(app)]
    assert "Tab: buttons" in seen[0] or PRESS in seen[0], (seen, "does not lead to", button)
    while seen[-1] != button + PRESS:
        app.send(events=TAB)
        seen.append(read_hint(app, seen[-1]))
        assert seen[-1] not in seen[:-1], (button, "is on no button", seen)


def starts_new_picture(app):
    shows(app, 12, 352, "Hello! Try FD 100 and press Enter.", 0, 320)
    follow(app, "Enter: draw it", text="FD 100\n")
    app.expect(240, 142, app.base)
    app.expect(240, 92, app.base + 11)
    hint(app, EMPTY_PROMPT)
    find(app, MY_WORK)
    follow(app, "Enter: press", ENTER)
    hint(app, "Arrows: choose   Enter: open   Tab: buttons")
    app.expect(80, 100, app.base)  # the line, five times smaller
    find(app, "New gives you a blank picture.")
    follow(app, "Enter: press", ENTER)
    hint(app, EMPTY_PROMPT)
    own_paper_is_clean(app)
    assert saved(app, "DESK/001.LWS").startswith(b"LWS")


def own_paper_is_clean(app):
    shows(app, 416, 0, "Learn", 12, 64)
    app.expect(240, 142, app.base + 7)
    app.expect(240, 192, app.base + 11)


def solves_challenge(app):
    find(app, LEARN)
    follow(app, "Enter: press", ENTER)
    shows(app, 76, 38, "Up to the sky", 0, 120)
    shows(app, 12, 368, "Type FD 60 and press Enter. Watch your turtle!", 0, 400)
    follow(app, "Enter: draw it", text="FD 60\n")
    hint(app, "You did it!   Enter: go on   Tab: buttons")
    assert saved(app, "LEARN.DAT") == bytes((1, 0, 0, 0))
    follow(app, "Enter: go on", ENTER)
    shows(app, 76, 38, "Around the bend", 0, 120)
    shows(app, 0, 16, "Esc", 28, 84)  # below Back
    app.send(events=ESC)
    own_paper_is_clean(app)


def tries_example(app):
    shows(app, 52, 16, "F1", 16, 52)  # below Book
    app.send(events=F1)
    hint(app, SHELF[0] + PRESS)
    follow(app, "Enter: press", ENTER)
    hint(app, SAMPLE)
    shows(app, 48, 44, "Meet your turtle", 0, 160)
    follow(app, "Enter: try it", ENTER)
    app.expect(240, 132, app.base)  # FD 60 BK 20
    app.expect(240, 152, app.base + 11)
    hint(app, EMPTY_PROMPT)
    shows(app, 0, 16, "Esc", 28, 84)
    app.send(events=ESC)
    own_paper_is_clean(app)


def reads_manual(app):
    app.send(events=F1)
    hint(app, SHELF[0] + PRESS)
    find(app, SHELF[1])
    follow(app, "Enter: press", ENTER)
    hint(app, CHAPTERS)
    follow(app, "Enter: open", ENTER)
    page(app, 0, 0)
    follow(app, "Arrows: turn", RIGHT)
    page(app, 0, 1)
    follow(app, "Enter: try it", ENTER)
    app.expect(240, 142, app.base)
    hint(app, EMPTY_PROMPT)
    app.send(events=ESC)  # as this page of the manual says
    page(app, 0, 1)
    for line in (CHAPTERS, SHELF[0] + PRESS, EMPTY_PROMPT):
        follow(app, "Esc: back", ESC)
        hint(app, line)
    own_paper_is_clean(app)


def saves_program(app):
    find(app, "Editor is for long programs.")
    follow(app, "Enter: press", ENTER)
    hint(app, EDITOR)
    follow(app, "Type your program", text=PROGRAM)
    follow(app, "F5: run", F5)
    for x, y in ((240, 162), (270, 132), (300, 162), (270, 192)):  # the four sides
        app.expect(x, y, app.base)
    hint(app, EMPTY_PROMPT)
    find(app, FILE_MENU)
    follow(app, "Enter: press", ENTER)
    hint(app, FILE[0] + PRESS)
    follow(app, "Enter: press", ENTER)
    hint(app, SAVE)
    name(app, "MYART")
    follow(app, "Type a name", text="\x08" * 5 + "SQUARE")
    name(app, "SQUARE")
    follow(app, "Enter: save", ENTER, clocks=30_000_000)
    hint(app, EMPTY_PROMPT)
    assert saved(app, "SQUARE.LGO") == PROGRAM.encode()


def quits(app):
    find(app, FILE_MENU)
    follow(app, "Enter: press", ENTER)
    hint(app, FILE[0] + PRESS)
    find(app, FILE[4])
    follow(app, "Enter: press", ENTER)
    for _ in range(12):
        if "LOGO" not in tasks(app.m):
            break
        app.m.step(5_000_000)
    assert "LOGO" not in tasks(app.m)
    app.back_where_it_started()
    assert saved(app, "DESK/002.LWS").startswith(b"LWS")


def journey(app):
    refuses_mouse(app)
    starts_new_picture(app)
    solves_challenge(app)
    tries_example(app)
    reads_manual(app)
    saves_program(app)
    quits(app)


def tasks(machine):
    return [task["name"] for task in machine.tool("task_list")["tasks"]]


def shell_lines(machine):
    return [line for line in machine.tool("console_cells", id=1)["lines"] if line]


def shell(machine, version):
    """Type LOGO at the prompt of a machine that runs no GUI."""
    keyboard_only(machine)
    for _ in range(2):
        machine.step(50_000_000)
    assert shell_lines(machine)[-1] == "/>" and "GUI" not in tasks(machine), tasks(machine)
    app = Logo(machine, "system")
    app.base = 0

    def prompt_again():
        """The shell takes the next command."""
        app.send("ls -1 /WORK/LOGO\n", clocks=50_000_000)
        lines = shell_lines(machine)
        assert lines[-1] == "/>" and "SQUARE.LGO" in lines and "GUI" not in tasks(machine), lines
    app.back_where_it_started = prompt_again
    return app


def desktop(machine, version):
    """Press F10 on the desktop, type logo and press Enter, as HELP LOGO says."""
    keyboard_only(machine)
    if version == "v1":  # its desktop has no floating windows, so Logo gets half of the screen
        machine.step(50_000_000)
        machine.step(50_000_000)
        machine.tool("console_send", id=1, events=letters("GUI\n"))
    app = Logo(machine, "logo", fresh=False)
    app.window = True
    app.base, app.x, app.y = (0, 256, 160) if version != "v1" else (240, 512, 32)
    app.shells(3 if version != "v1" else 2)
    for _ in range(3):
        machine.step(50_000_000)

    def screen():
        consoles = [(c["id"], c["w"], c["h"]) for c in machine.tool("console_list")["consoles"]]
        return consoles, pixels(app, 0, 0, 480), pixels(app, 0, 416, 480)
    before = screen()
    assert "GUI" in tasks(machine) and "LOGO" not in tasks(machine), tasks(machine)
    machine.tool("console_send", id=1, events=F10 + letters("logo\n"))
    app.expect(240, 192, app.base + 11, tries=60)

    def window_closed():
        for _ in range(20):
            if screen() == before:
                return
            machine.step(5_000_000)
        raise AssertionError("the desktop is not as it was before Logo")
    app.back_where_it_started = window_closed
    return app


RUNS = (
    ("v1", "build/system-v1.img", shell),
    ("v2", "build/system-v2.img", shell),
    ("v1", "build/system-v1.img", desktop),
    ("v2", "build/default.img", desktop),
    ("hardware", "build/system-v2.img", shell),
    ("hardware", "build/default.img", desktop),
)

if __name__ == "__main__":
    run_all(((journey,),), runs=RUNS)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
