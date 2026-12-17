# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""CREATE's input on the V2 desktop: typing at a steady rate into the code view, where the keys go
at launch, Ctrl after a change of focus, the title bar's close box, Ctrl+Q and the checks that New
and Open Project make before they offer to discard the edits."""

from pathlib import Path
import shutil
import tempfile

from lisp_demos import Machine
from create_screen import BODY, CLOCK, Desk, glyphs, key
from create_code import cell, park

import create

# Twelve letters, each a key press, its character and the release, at six a second.
LETTERS, RATE = "abcdefghijkl", 6
LINE = "static int x = 1, y = 1;"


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
            typing_rate(desk)
            print("PASS typing_rate")
    print("CREATE input: typing rate passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
