# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Build a LIBKIT program on the machine and use it: in /SRC/KIT on the V2 desktop image, MAKE runs CC
and LD with the disk's own headers and libraries. Then NOTES opens its window, takes one note by Enter
and one by the Add button, which gives the keys back to the field for a third, and prints all three when
Escape closes it."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from compact import DOWN, UP, motion  # noqa: E402
from lisp_demos import Machine  # noqa: E402

SHELL = 3
ENTER, ESCAPE = 40, 41
PROMPT = "/SRC/KIT>"
ADD = motion(543, 172)  # the pointer over NOTES' Add button


def lines(machine):
    return [line for line in machine.tool("console_cells", id=SHELL)["lines"] if line]


def wait_for(machine, description, ready, steps=150):
    for _ in range(steps):
        machine.step(10_000_000)
        if ready():
            return
    raise RuntimeError((description, lines(machine), machine.console()[-6:]))


def shell(machine, text):
    machine.tool("console_send", id=SHELL, text=text + "\n")


def send(machine, *events):
    machine.tool("console_send", id=1, events=list(events))
    machine.step(20_000_000)


def typed(text):
    return [0x07000000 | ord(ch) for ch in text]


def tap(code):
    return [0x01010000 | code, 0x01000000 | code]


def build(machine):
    shell(machine, "cd /SRC/KIT")
    wait_for(machine, "the folder", lambda: lines(machine)[-1:] == [PROMPT], steps=20)
    shell(machine, "make")
    wait_for(machine, "make to end", lambda: lines(machine)[-1:] == [PROMPT])
    built = lines(machine)
    shell(machine, "ls -1")
    wait_for(machine, "ls", lambda: lines(machine)[-1:] == [PROMPT], steps=20)
    if "NOTES" not in lines(machine):
        raise RuntimeError(("MAKE built no NOTES", built))


def main():
    with Machine("build/aevum-mcp", "build/kernel.c32n", "build/gui-v2.img", "--graphics", "v2",
                 "--disk-volatile") as machine:
        for _ in range(3):
            machine.step(50_000_000)
        build(machine)
        shell(machine, "./NOTES")
        wait_for(machine, "NOTES' window", lambda: "GUI lists 2" in machine.console(), steps=20)
        send(machine, *typed("milk"), *tap(ENTER))
        send(machine, *typed("bread"))
        send(machine, ADD, DOWN, UP)
        send(machine, *typed("eggs"), *tap(ENTER))
        send(machine, *tap(ESCAPE))
        notes = ["milk", "bread", "eggs", PROMPT]
        wait_for(machine, "the notes", lambda: lines(machine)[-4:] == notes, steps=20)
    print("LIBKIT program built and run on the machine")


main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
