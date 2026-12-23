# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Try the manual's examples in Logo, and read it from disks where it is missing or damaged."""

from pathlib import Path
import subprocess

from logo_keys import EDITOR, EMPTY_PROMPT, PRESS, code, hint, outlined, prompt, run_all, shows
from logo_manual import CHAPTERS, F1, SAMPLE, SHELF, TEXT, open_manual, page
from logo_walk import (DOWN, DRAFT, ENTER, ESC, F2, F5, F6, LEFT, PAUSED, RIGHT, RUNNING, TAB,
                       press)

FILE = "/SYS/HELP/LOGOBOOK.TXT"


def own_work(app):
    """The child's drawing, draft and program, as own_work_stays finds them."""
    app.send(events=F2)
    app.send("LT 9")
    app.send(events=F2)
    app.send("RT 90 FD 60\n", clocks=25_000_000)
    app.expect(300, 192, app.base + 11)
    app.send("BK 7")


def own_work_stays(app):
    hint(app, DRAFT)
    prompt(app, "BK 7")
    app.expect(270, 192, app.base)
    app.expect(300, 192, app.base + 11)
    app.expect(240, 162, app.base + 7)
    press(app, F2, EDITOR)
    code(app, "LT 9")
    app.send(events=F2)


def tried_example_comes_back(app):
    own_work(app)
    open_manual(app, 0)
    app.send(events=RIGHT)
    page(app, 0, 1)
    app.send(events=ENTER, clocks=25_000_000)
    hint(app, EMPTY_PROMPT)
    app.expect(240, 142, app.base)
    app.expect(240, 92, app.base + 11)
    app.expect(270, 192, app.base + 7)
    for _ in range(5):
        app.send(events=TAB)
    hint(app, "Back goes to the manual." + PRESS)
    press(app, ENTER, SAMPLE)
    page(app, 0, 1)
    app.send(events=ENTER, clocks=25_000_000)
    hint(app, EMPTY_PROMPT)
    app.send("FD 9")
    press(app, ESC, EMPTY_PROMPT)  # the line first
    app.send(events=F1)  # look at another page meanwhile
    app.send(events=RIGHT)
    app.send(events=ENTER)
    app.send(events=DOWN)
    app.send(events=ENTER)
    page(app, 1, 0)
    for line in (CHAPTERS, SHELF[0] + PRESS, EMPTY_PROMPT, SAMPLE):
        press(app, ESC, line)
    page(app, 0, 1)
    for line in (CHAPTERS, SHELF[0] + PRESS, DRAFT):
        press(app, ESC, line)
    own_work_stays(app)


def runs_and_steps_an_example(app):
    open_manual(app, 0)
    app.send(events=RIGHT)
    app.send(events=F6, clocks=25_000_000)
    hint(app, PAUSED)
    press(app, F5, EMPTY_PROMPT)
    app.expect(240, 92, app.base + 11)
    press(app, ESC, SAMPLE)
    app.send(events=F5, clocks=25_000_000)
    app.expect(240, 92, app.base + 11)
    press(app, ESC, SAMPLE)
    app.send(events=LEFT)
    app.send(events=F5)  # no example here, so this runs the empty program
    shows(app, 12, 368, "Type FD 100 or try the Book.", 0, 280)
    page(app, 0, 0)
    app.send(events=ESC)
    app.send(events=ESC)
    app.send(events=ESC)
    app.send("FOREVER []\n")
    press(app, F1, RUNNING)  # F1 waits during a run
    app.send(events=ESC)
    press(app, ESC, EMPTY_PROMPT)


def remove(disk):
    subprocess.run(["build/aevum-disk", disk, "rm", FILE], check=True)


def replace(disk, data):
    copy = Path(f"{disk}.txt")
    copy.write_bytes(data)
    subprocess.run(["build/aevum-disk", disk, "write", copy, FILE], check=True)


def enlarge(disk):
    replace(disk, b"= 1 Too long\n" + b"x" * 32768)


def spoil(disk):
    replace(disk, b"No chapters here\n")


def overfill(disk):
    """Pages that are too long, too wide and too long by their examples, and then a good one."""
    text = b"x\n" * 400
    wide = b"y" * 90 + b"\n"
    replace(disk, b"= 1 Too much\n" + b"\n-\n".join(
        (text, wide, b"    \n" * 900, b"Try this\n\n" + b"    FD 9\n" * 30, b"Good\n\n    FD 100"))
        + b"\n")


def still_usable(app, reason):
    app.send(events=F1)
    app.send(events=RIGHT)
    for _ in range(2):
        app.send(events=ENTER)
        shows(app, 12, 368, reason, 0, 400)
        hint(app, SHELF[1] + PRESS)
        outlined(app, 112, 174, 256, 26, "Manual")
        shows(app, 200, 139, "Examples", 8, 80)
        shows(app, 200, 219, "Word book", 4, 80)
    app.send(events=LEFT)
    app.send(events=ENTER)
    press(app, ENTER, EMPTY_PROMPT)
    app.expect(240, 162, app.base)


def missing_manual(app):
    still_usable(app, "The manual is not on this disk.")


def damaged_manual(app):
    still_usable(app, "Cannot read the manual. Check the disk.")


def overfilled_manual(app):
    reason = "This page is too long. Some of it is missing."
    open_manual(app, 0)
    for events in (None, RIGHT, RIGHT, RIGHT):
        if events:
            app.send(events=events)
        shows(app, 12, 368, reason, 0, 400)
        hint(app, TEXT)  # so there is nothing to try
        shows(app, 164, 321, "", 0, 72)
        app.expect(4, 330, app.base + 1)  # nothing is painted beside or below the page
        shows(app, 12, 352, "Hello! Try FD 100 and press Enter.", 0, 320)
    press(app, RIGHT, SAMPLE)
    shows(app, 16, 58, "Good", 0, 80)
    shows(app, 48, 90, "FD 100", 0, 80)
    app.send(events=ENTER, clocks=25_000_000)
    hint(app, EMPTY_PROMPT)
    app.expect(240, 92, app.base + 11)
    press(app, ESC, SAMPLE)
    for line in (CHAPTERS, SHELF[0] + PRESS, EMPTY_PROMPT):
        press(app, ESC, line)
    app.send("FD 60\n", clocks=25_000_000)
    app.expect(240, 162, app.base)


TESTS = (
    (runs_and_steps_an_example,),
    (tried_example_comes_back,),
)
PREPARED = ((remove, (missing_manual,)), (enlarge, (damaged_manual,)), (spoil, (damaged_manual,)),
            (overfill, (overfilled_manual,)))

if __name__ == "__main__":
    run_all(TESTS, PREPARED)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
