# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""CREATE's input on the V2 desktop: typing at a steady rate into the code view, where the keys go
at launch, Ctrl after a change of focus, the title bar's close box, Ctrl+Q and the checks that New
and Open Project make before they offer to discard the edits."""

import base64
from pathlib import Path
import shutil
import tempfile

from lisp_demos import Machine
from create_screen import BODY, CLOCK, CTRL, KEY_S, Desk, glyphs, key
from create_code import cell, park, theme

import create

# Twelve letters, each a key press, its character and the release, at six a second.
LETTERS, RATE = "abcdefghijkl", 6
KEY_Q, F11 = 20, 68
LINE = "static int x = 1, y = 1;"
# The close box, the title's last three cells, over the window's top right corner.
CLOSE_BOX = (BODY[0] + BODY[2] - 12, BODY[1] - 8)


def code_line(desk, line, count=40):
    return glyphs(desk.region(*cell(line, 1), 8 * count, 16), 0, 0, count)


def letter(c):
    code = 4 + ord(c) - ord("a")
    return [key(code), 0x07000000 | ord(c), key(code, False)]


def typing_rate(desk):
    """Every letter typed at six a second reaches the code in order, after x = on line 10."""
    x, y = cell(10, 16)
    desk.click(x + 2, y + 6, ticks=2)
    for c in LETTERS:
        desk.push(*letter(c))
        desk.m.step(CLOCK // RATE)
    desk.step(4)
    park(desk)
    # The caret now stands on the 1 after the letters.
    want = LINE[:15] + LETTERS
    assert code_line(desk, 10).startswith(want), code_line(desk, 10)


def focused(desk):
    return next(line for line in reversed(desk.lines(1)) if line.startswith("GUI focus "))


def ctrl_focus(desk):
    """Ctrl pressed in CREATE and released after F11 has moved the keyboard to the shell's window:
    back in CREATE, a typed a goes into the code rather than selecting all of it."""
    studio = focused(desk)
    desk.act(key(CTRL), key(F11), key(F11, False), ticks=2)
    assert focused(desk) != studio, desk.lines(1)[-4:]
    desk.act(key(CTRL, False), ticks=2)
    for _ in range(4):
        if focused(desk) == studio:
            break
        desk.act(key(F11), key(F11, False), ticks=2)
    assert focused(desk) == studio, desk.lines(1)[-4:]
    desk.act(*letter("a"), ticks=2)
    park(desk)
    assert code_line(desk, 10).startswith(LINE[:15] + LETTERS + "a"), code_line(desk, 10)


def saved_source(desk):
    """GAME.C as the disk holds it, read in the chunks fs.read gives."""
    text, offset = b"", 0
    while True:
        reply = desk.m.tool("fs.read", path="/WORK/TEST/GAME.C", offset=offset)
        text += base64.b64decode(reply["contentBase64"])
        offset = reply["nextOffset"]
        if reply["eof"]:
            return text.decode()


def prompt_button(desk, label):
    below = label != "Discard"
    desk.wait(lambda: create.prompt_text(desk, BODY, label, below=below), "the save prompt", ticks=10)
    return create.prompt_text(desk, BODY, label, below=below)


def close_box(desk):
    """With edits pending the title's close box asks Save, Discard or Cancel: Cancel keeps CREATE
    and Discard ends it without writing GAME.C. With none pending it ends CREATE at once."""
    desk.click(*CLOSE_BOX, ticks=2)
    cancel = prompt_button(desk, "Cancel")
    assert "CREATE" in desk.tasks(), "the close box ended CREATE with edits pending"
    desk.click(cancel[0] + 8, cancel[1] + 8, ticks=2)
    assert "CREATE" in desk.tasks() and not create.prompt_text(desk, BODY, "Discard")
    desk.click(*CLOSE_BOX, ticks=2)
    discard = prompt_button(desk, "Discard")
    desk.click(discard[0] + 8, discard[1] + 8, ticks=2)
    desk.wait(lambda: "CREATE" not in desk.tasks(), "Discard to end CREATE")
    assert LETTERS not in saved_source(desk), "Discard wrote GAME.C"
    create.launch(desk, "create test")
    desk.click(*CLOSE_BOX, ticks=2)
    desk.wait(lambda: "CREATE" not in desk.tasks(), "the close box to end CREATE")


def work_quit(desk):
    """Under WORK, which has no global bar, Ctrl+Q runs Quit through the save prompt: Cancel keeps
    CREATE, and Save writes the edit to GAME.C and ends it."""
    create.launch(desk, "create test")
    theme(desk, "WORK")
    x, y = cell(10, 16)
    desk.click(x + 2, y + 6, ticks=2)
    desk.act(*letter("q"), ticks=2)
    quit_keys = [key(CTRL), key(KEY_Q), key(KEY_Q, False), key(CTRL, False)]
    desk.act(*quit_keys, ticks=2)
    cancel = prompt_button(desk, "Cancel")
    desk.click(cancel[0] + 8, cancel[1] + 8, ticks=2)
    assert "CREATE" in desk.tasks(), "Cancel ended CREATE"
    desk.act(*quit_keys, ticks=2)
    save = prompt_button(desk, "Save")
    desk.click(save[0] + 8, save[1] + 8, ticks=2)
    desk.wait(lambda: "CREATE" not in desk.tasks(), "Save to end CREATE")
    assert "x = q1," in saved_source(desk), "Save did not write the edit"
    theme(desk, "FRIENDLY")


def main():
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        image = folder / "input.img"
        shutil.copyfile(create.IMAGE, image)
        create.fixtures(folder, image)
        with Machine("build/cons32-mcp", "build/kernel.c32n", image, "--graphics", "v2", "--disk-volatile") as m:
            desk = Desk(m)
            desk.step(8)
            create.launch(desk, "create test")
            desk.act(key(CTRL), key(KEY_S), key(KEY_S, False), key(CTRL, False), ticks=2)
            typing_rate(desk)
            print("PASS typing_rate")
            ctrl_focus(desk)
            print("PASS ctrl_focus")
            close_box(desk)
            print("PASS close_box")
            work_quit(desk)
            print("PASS work_quit")
    print("CREATE input: typing rate, Ctrl and focus, the close box and Ctrl+Q under WORK passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
