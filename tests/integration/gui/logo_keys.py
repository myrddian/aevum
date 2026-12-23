# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check that Logo shows its keys and hints, full screen and in a window."""

from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from logo import Logo, boot, key

FONT = Path("build/font8x16.bin").read_bytes()
PRESS = "   Enter: press   Esc: back"
STOPS = "   Enter: press   Esc: stop"  # the same while a program runs or waits
EMPTY_PROMPT = "Enter: draw it   Up: last line   Tab: buttons"
EDITOR = "Type your program   F5: run   Esc: buttons"


def drawn(text, before, width):
    """The set pixels of 16 rows, width across, with text starting before pixels in."""
    rows = []
    for row in range(16):
        bits = "".join(f"{FONT[ord(c) * 16 + row]:08b}" for c in text)
        rows.append([bit == "1" for bit in ("0" * before + bits).ljust(width, "0")])
    return rows


def pixels(app, x, y, width):
    """16 rows of palette numbers. One read covers at most 64 columns."""
    rows = [b""] * 16
    for left in range(0, width, 64):
        part = app.m.tool("frame_read", layer="raster", x=app.x + x + left, y=app.y + y,
                          w=min(64, width - left), h=16)["rows"]
        rows = [row + bytes.fromhex(more) for row, more in zip(rows, part)]
    return rows


def shows(app, x, y, text, before, width, rows=(0, 16), ink=None, tries=20):
    """Wait until these rows of the area hold only this text, in one ink on one paper."""
    want = drawn(text, before, width)[slice(*rows)]
    for _ in range(tries):
        seen = pixels(app, x, y, width)[slice(*rows)]
        paper = seen[0][0]
        inks = {pixel for row in seen for pixel in row} - {paper}
        right_ink = ink is None or inks == {app.base + ink}
        if (len(inks) == bool(text) and right_ink
                and [[p != paper for p in row] for row in seen] == want):
            return
        app.m.step(5_000_000)
    raise AssertionError((text, x, y, app.m.console()[-3:]))


def hint(app, text):
    shows(app, 0, 400, text, 12, 480)


def letters(text):
    return [0x07000000 | ord(c) for c in text]


def prompt(app, text):
    """The draft, above the row of its cursor, and nothing after it."""
    shows(app, 32, 384, text, 0, 128, rows=(0, 14))


def code(app, *lines):
    """The first lines of the editor. The cursor is at the end of the last one, past its text."""
    for row, line in enumerate(lines):
        if line:
            shows(app, 32, 64 + 16 * row, line, 0, 8 * len(line))


def outlined(app, x, y, w, h, name, key_name=None):
    """A red line two pixels wide and a white one inside it, clear of the name and key. Without a key
    the button is one row high, with its name in the middle."""
    red, white = app.base + 8, app.base + 7
    for near, colour in ((0, red), (1, red), (2, white)):
        for at in ((x + near, y + h // 2), (x + w - 1 - near, y + h // 2),
                   (x + w // 2, y + near), (x + w // 2, y + h - 1 - near)):
            app.expect(*at, colour)
    labels = ((name, y + 5, (0, 16)),)
    if key_name is not None:
        labels = ((name, y, (3, 16)), (key_name, y + 16, (0, 13)))
    for text, top, rows in labels:
        left = (x + (w - 8 * len(text)) // 2) // 4 * 4
        shows(app, x + 4, top, text, left - x - 4, w - 8, rows=rows)


def waits(app, x, width, name, key_name):
    """During a run a top bar button keeps its place, in one muted colour on the dark bar."""
    for text, y in ((name, 0), (key_name, 16)):
        if text:
            left = (x + (width - 8 * len(text)) // 2) // 4 * 4
            shows(app, left, y, text, 0, 8 * len(text), ink=13)
        else:
            shows(app, x, y, "", 0, width)
    app.expect(x + width - 1, 1, app.base + 1)


def shows_keys(app):
    hint(app, EMPTY_PROMPT)
    shows(app, 8, 432, "F5", 24, 64)
    shows(app, 84, 432, "F6", 20, 60)
    shows(app, 156, 432, "", 0, 64)  # nothing to stop
    shows(app, 232, 432, "Ctrl+R", 4, 60)
    shows(app, 52, 16, "F1", 16, 52)
    shows(app, 336, 16, "Ctrl+G", 8, 80)  # right of the save light
    shows(app, 416, 16, "Ctrl+T", 8, 64)
    shows(app, 300, 432, "F8", 64, 180)  # under the slider, x 348 to 399
    app.send("FD 5")
    hint(app, "Enter: draw it   Esc: clear line   Tab: buttons")
    app.send(events=key(41))
    hint(app, EMPTY_PROMPT)


def shows_outline(app):
    app.send(events=key(43))
    hint(app, "Run draws your program." + PRESS)
    outlined(app, 8, 416, 64, 32, "Run", "F5")
    app.send(events=key(43) * 10)
    hint(app, "Learn gives you a challenge." + PRESS)
    outlined(app, 416, 0, 64, 32, "Learn", "Ctrl+T")
    app.send(events=key(41))
    hint(app, EMPTY_PROMPT)


def shows_running(app):
    app.send("FOREVER []\n")
    hint(app, "F5: pause   F6: one step   Esc: stop")
    shows(app, 8, 416, "Pause", 12, 64, rows=(2, 16))  # the button starts two rows down
    shows(app, 156, 432, "Esc", 20, 64)
    waits(app, 0, 52, "File", "")
    waits(app, 104, 68, "Editor", "F2")
    waits(app, 324, 92, "My work", "Ctrl+G")
    waits(app, 416, 64, "Learn", "Ctrl+T")
    app.expect(329, 14, app.base + 10)  # the save light: this run is not saved yet
    app.send(events=key(62))
    # The turtle is high on the paper, so the watch panel is at its lowest here.
    hint(app, "F6: next step   F5: keep going   Esc: stop")
    shows(app, 384, 16, "F3", 40, 96)
    app.send(events=key(41))
    hint(app, "Enter: draw it   Esc: clear line   Tab: buttons")
    app.send(events=key(41))
    hint(app, EMPTY_PROMPT)


def shows_open_screen(app):
    """The name of what is showing is yellow, and the save light stays beside My work."""
    for scan, x, width, name, before in ((58, 52, 52, "Book", 8), (59, 104, 68, "Editor", 8),
                                         (60, 248, 76, "Inspect", 8)):
        shows(app, x, 0, name, before, width, ink=7)
        app.send(events=key(scan))
        shows(app, x, 0, name, before, width, ink=10)
        app.send(events=key(scan))
        shows(app, x, 0, name, before, width, ink=7)
    app.expect(329, 14, app.base + 11)


def shows_panels(app):
    app.send(events=key(61))
    hint(app, "Nothing typed yet.   Esc: back   Tab: buttons")
    app.send(events=key(41))
    app.send("FD 5\n")
    hint(app, EMPTY_PROMPT)
    app.send(events=key(61))
    hint(app, "Up, Down: choose   Enter: keep   Esc: back   Tab: buttons")
    shows(app, 8, 322, "", 0, 320)  # left of Keep all, nothing repeats the hint
    app.send(events=key(41))
    app.click(24, 12)
    hint(app, "Save your program to the disk." + PRESS)
    outlined(app, 112, 94, 256, 26, "Save program")
    app.expect(112, 140, app.base + 7)  # the second item has no outline
    app.send(events=key(41))
    app.send(events=key(224)[:1] + key(23) + key(224)[1:])
    hint(app, EMPTY_PROMPT)
    shows(app, 84, 16, "F1", 28, 76)
    shows(app, 368, 16, "", 0, 112)  # no Next before the challenge is solved
    shows(app, 232, 432, "", 0, 60)  # Retry does what Reset does
    app.send("FD 60\n", clocks=25_000_000)
    hint(app, "You did it!   Enter: go on   Tab: buttons")
    shows(app, 368, 16, "Enter", 36, 112)
    app.send("FOREVER []\n")
    waits(app, 84, 76, "Hint", "F1")
    waits(app, 160, 84, "Retry", "Ctrl+R")
    app.send(events=key(41))
    hint(app, "Enter: draw it   Esc: clear line   Tab: buttons")
    app.send(events=key(41))
    hint(app, EMPTY_PROMPT)
    app.send(events=key(41))  # the line is clear, so this leaves Learn
    shows(app, 416, 16, "Ctrl+T", 8, 64)


def shows_editor_keys(app):
    """The editor names only the keys that work there. Ctrl+S needs the child's own program."""
    own, practice = "F5 Run   Ctrl+S Save   F2 Paper", "F5 Run   F2 Paper"

    def editor(keys):
        app.send(events=key(59))
        shows(app, 228, 40, keys, 8 * (len(own) - len(keys)), 252)
        shows(app, 8, 328, "Ctrl+A All   C Copy   X Cut   V Paste   Z Undo   Y Redo", 4, 464)
        app.send(events=key(59))
        hint(app, EMPTY_PROMPT)
    editor(own)
    app.send(events=key(224)[:1] + key(23) + key(224)[1:])
    editor(practice)
    app.send(events=key(41))
    app.send(events=key(58))
    app.send("\n")
    app.send("\n", clocks=25_000_000)
    editor(practice)
    app.send(events=key(41))


def shows_example(app):
    app.send(events=key(58))
    hint(app, "Examples are programs to try." + PRESS)
    app.send("\n")
    hint(app, "Enter: try it   Arrows: turn   Esc: back   Tab: buttons")
    app.send("\n", clocks=25_000_000)
    hint(app, EMPTY_PROMPT)
    app.send(events=key(43) * 8)
    hint(app, "Keep saves it in your program." + PRESS)
    outlined(app, 244, 0, 124, 32, "Keep", "F4")
    app.send(events=key(41))
    hint(app, EMPTY_PROMPT)
    app.send("FOREVER []\n")
    waits(app, 160, 84, "Editor", "F2")  # the pointer still lies over Back
    waits(app, 244, 124, "Keep", "F4")
    app.send(events=key(41))
    hint(app, "Enter: draw it   Esc: clear line   Tab: buttons")
    app.send(events=key(41))
    hint(app, EMPTY_PROMPT)


def full_screen(machine):
    app = Logo(machine, "system")
    app.base = 0
    return app


def window(machine):
    app = Logo(machine, "desktop")
    app.base = 0
    return app


def work_window(machine):
    """In the WORK theme Logo paints with palette entries 240 to 255."""
    app = Logo(machine, "desktop", fresh=False)
    app.base = 240
    app.expect(240, 192, app.base + 11, tries=60)
    return app


# The image, how Logo starts and the theme, where it is not the one of the image.
RUNS = (
    ("build/system-v2.img", full_screen, None),
    ("build/default.img", window, None),
)
WORK = ("build/default.img", work_window, "WORK")


def lose_my_work(disk):
    """Put a file where Logo keeps My work, so that saving the open picture always fails there."""
    for args in (("mkdir", "/WORK/LOGO"), ("write", __file__, "/WORK/LOGO/DESK")):
        subprocess.run(["build/aevum-disk", disk, *args], check=True)


def use_theme(disk, theme):
    config = Path(f"{disk}.cfg")
    subprocess.run(["build/aevum-disk", disk, "get", "/SYS/BOOT.CFG", config], check=True)
    lines = [line for line in config.read_text().splitlines() if not line.startswith("THEME=")]
    config.write_text("\n".join(lines + ["THEME=" + theme, ""]))
    subprocess.run(["build/aevum-disk", disk, "write", config, "/SYS/BOOT.CFG"], check=True)


def check(directory, tests, source, start, theme, prepare=None):
    """Run these tests one after another in one Logo on a disk of its own."""
    change = prepare.__name__ if prepare else "stock"
    disk = Path(directory) / "-".join((tests[0].__name__, change, start.__name__ + ".img"))
    shutil.copyfile(source, disk)
    if prepare:
        prepare(disk)
    if theme:
        use_theme(disk, theme)
    with boot(disk) as machine:
        app = start(machine)
        app.disk = disk
        for test in tests:
            test(app)
        for _ in range(3):  # the disk must be idle at the end, so let the autosave finish
            machine.step(40_000_000)
    names = ", ".join(test.__name__.replace("_", " ") for test in tests)
    print("Logo", start.__name__.replace("_", " "), "passed:", names)


def run_all(groups, prepared=(), desktop=(), runs=RUNS):
    """Run each group of tests in every presentation. A prepared group comes with a function that
    changes its disk first, and a desktop group needs the desktop. boot() waits while too many
    machines run, counting those of the other Logo suites that make runs alongside.
    """
    workers = os.cpu_count()
    with tempfile.TemporaryDirectory() as directory, ThreadPoolExecutor(workers) as pool:
        jobs = [(None, tests) for tests in groups] + list(prepared)
        todo = [(prepare, tests, run) for prepare, tests in jobs for run in runs]
        todo += [(None, tests, RUNS[1]) for tests in desktop]
        for job in [pool.submit(check, directory, tests, *run, prepare)
                    for prepare, tests, run in todo]:
            job.result()


if __name__ == "__main__":
    run_all(((shows_keys, shows_outline, shows_running, shows_open_screen, shows_panels,
              shows_editor_keys, shows_example),), runs=RUNS + (WORK,))

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
