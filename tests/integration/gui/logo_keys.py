# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check that Logo shows its keys and hints, full screen and in a window."""

from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import shutil
import tempfile

from logo import Logo, boot, key

FONT = Path("build/font8x16.bin").read_bytes()
PRESS = "   Enter: press   Esc: back"
EMPTY_PROMPT = "Enter: draw it   Up: last line   Tab: buttons"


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


def shows(app, x, y, text, before, width, skip=0, ink=None, tries=20):
    """Wait until the area, below any skipped rows, holds only this text in one ink on one paper."""
    want = drawn(text, before, width)[skip:]
    for _ in range(tries):
        rows = pixels(app, x, y, width)[skip:]
        paper = rows[0][0]
        inks = {pixel for row in rows for pixel in row} - {paper}
        right_ink = ink is None or inks == {app.base + ink}
        if (len(inks) == bool(text) and right_ink
                and [[p != paper for p in row] for row in rows] == want):
            return
        app.m.step(5_000_000)
    raise AssertionError((text, x, y, app.m.console()[-3:]))


def hint(app, text):
    shows(app, 0, 400, text, 12, 480)


def shows_keys(app):
    hint(app, EMPTY_PROMPT)
    shows(app, 8, 432, "F5", 24, 64)
    shows(app, 84, 432, "F6", 20, 60)
    shows(app, 156, 432, "", 0, 64)  # nothing to stop
    shows(app, 232, 432, "Ctrl+R", 4, 60)
    shows(app, 52, 16, "F1", 16, 52)
    shows(app, 336, 16, "Ctrl+G", 8, 80)  # right of the save light
    app.send("FD 5")
    hint(app, "Enter: draw it   Esc: clear line   Tab: buttons")
    app.send(events=key(41))
    hint(app, EMPTY_PROMPT)


def shows_outline(app):
    app.send(events=key(43) * 6)
    hint(app, "Run draws your program." + PRESS)
    app.send(events=key(43) * 5)
    hint(app, "Learn gives you a challenge." + PRESS)
    app.send(events=key(41))
    hint(app, EMPTY_PROMPT)


def shows_running(app):
    app.send("FOREVER []\n")
    hint(app, "F5: pause   F6: one step   Esc: stop")
    shows(app, 8, 416, "Pause", 12, 64, skip=2)  # the button starts two rows down
    shows(app, 156, 432, "Esc", 20, 64)
    shows(app, 324, 16, "", 0, 92)  # My work waits for the program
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
    hint(app, "Up, Down: choose   Enter: keep it   Tab: buttons")
    app.send(events=key(41))
    app.click(24, 12)
    hint(app, "Up, Down: choose   Enter: pick   Tab: buttons")
    app.expect(116, 100, app.base + 10)  # the first item is chosen
    app.expect(116, 140, app.base + 7)
    app.send(events=key(41))
    app.send(events=key(224)[:1] + key(23) + key(224)[1:])
    hint(app, EMPTY_PROMPT)
    shows(app, 84, 16, "F1", 28, 76)
    shows(app, 368, 16, "", 0, 112)  # no Next before the challenge is solved
    app.send("FD 60\n", clocks=25_000_000)
    hint(app, "You did it!   Enter: go on   Tab: buttons")
    shows(app, 368, 16, "Enter", 36, 112)
    app.send(events=key(41))
    hint(app, EMPTY_PROMPT)


def full_screen(machine, version):
    app = Logo(machine, "system")
    app.base = 0
    return app


def window(machine, version):
    if version == "v2":
        app = Logo(machine, "desktop")
        app.base = 0
        return app
    # V1 starts the WORK theme, where Logo paints with palette entries 240 to 255.
    machine.step(50_000_000)
    machine.step(50_000_000)
    machine.tool("console_send", id=1, events=[0x07000000 | ord(c) for c in "GUI\n"])
    app = Logo(machine, "gui", fresh=False)
    app.base = 240
    app.expect(240, 192, app.base + 11, tries=200)
    return app


def check(directory, version, source, start):
    disk = Path(directory) / (start.__name__ + "-" + version + ".img")
    shutil.copyfile(source, disk)
    with boot(disk, version) as machine:
        app = start(machine, version)
        shows_keys(app)
        shows_outline(app)
        shows_running(app)
        shows_open_screen(app)
        shows_panels(app)
    print("Logo", version, start.__name__.replace("_", " "), "keys and hints passed")


RUNS = (
    ("v1", "build/system-v1.img", full_screen),
    ("v2", "build/system-v2.img", full_screen),
    ("v1", "build/system-v1.img", window),
    ("v2", "build/default.img", window),
)

if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory, ThreadPoolExecutor(len(RUNS)) as pool:
        for run in [pool.submit(check, directory, *run) for run in RUNS]:
            run.result()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
