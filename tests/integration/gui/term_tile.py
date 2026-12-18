# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""A LIBKIT window that fills a tile (system/gui/layout.HC PaneReserve): on gui-v2.img, which boots to
the tiled MAIN frame, the menu probe installed as /BIN/TERM is run from the command line. The frame
stays MAIN, the probe's window fills the right half of the screen under its title strip, a split of
its tile and the close of the new pane resize it, and it redraws at each size. A TERM that ends, or
that opens no window within 5 s, gives its reserved tile back, and one that ends before its tile is
kept runs once and gets no pane."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from lisp_demos import Machine  # noqa: E402
from create_screen import Desk, key  # noqa: E402

F10 = 67
# The tiled pane area is rows 1 to 44 of 16 pixels; a split of the full MAIN pane gives the probe the
# right half, 64 columns, and its body is all but the title row.
LEFT, TOP, WIDTH, HEIGHT = 512, 16, 512, 704


class Tiles(Desk):
    def log(self):
        return self.lines(1)

    def command(self, text, ticks=2):
        """F10, then text and Return on the command line, as console 1 gets it from the keyboard."""
        events = [key(F10), key(F10, False)] + [0x07000000 | ord(c) for c in text] + [0x0700000A]
        self.m.tool("console_send", id=1, events=events)
        self.step(ticks)

    def printed(self):
        """Every line of every console, where the probe's output lands."""
        out = []
        for console in self.m.tool("console_list")["consoles"]:
            out += self.lines(console["id"])
        return out

    def wait(self, predicate, what, ticks=40):
        for _ in range(ticks):
            self.step()
            if predicate():
                return
        raise AssertionError((what, self.log()[-8:]))

    def wait_printed(self, needle, what, ticks=40):
        self.wait(lambda: needle in self.printed(), what, ticks)

    def face(self):
        """The probe window's face colour, inside the 320 x 208 image it opens with."""
        return self.pixel(LEFT + 8, TOP + 16 + 8)


def fills_tile(t):
    t.wait_printed("READY", "the probe to open its window")
    t.wait_printed("PLACE 512 688", "the probe to be resized to its tile's body")
    t.step(2)
    log = t.log()
    assert not any(line == "GUI frame DESKTOP" for line in log), log
    face = t.face()
    shell_body = t.pixel(100, 600)
    assert face != shell_body, (face, shell_body)
    corner = t.pixel(LEFT + WIDTH - 4, TOP + HEIGHT - 4)
    assert corner == face, ("the probe did not redraw at its tile's size", corner, face)
    # The probe's window stays inside its tile: the left pane, the shell's, keeps its own colours.
    assert t.pixel(LEFT - 4, TOP + HEIGHT - 4) != face


def split_resizes(t):
    face = t.face()
    t.command("split")
    t.wait_printed("PLACE 512 336", "the split to reach the probe as a resize")
    t.step(2)
    assert t.pixel(LEFT + WIDTH - 4, TOP + 352 - 4) == face
    assert t.pixel(LEFT + WIDTH - 4, TOP + 352 + 40) != face
    before = t.printed().count("PLACE 512 688")
    t.command("close")
    t.wait(lambda: t.printed().count("PLACE 512 688") > before, "the close to give the probe its tile back")
    t.step(2)
    assert t.pixel(LEFT + WIDTH - 4, TOP + HEIGHT - 4) == face


def reservation_ends(t, args, kept, seconds):
    """TERM args opens no window: its reserved tile is kept for kept seconds and then closes within
    seconds. The GUI's log scrolls, so lines are found after the reservation's own, which names its
    task."""
    old = [line for line in t.log() if line.startswith("GUI reserve")]
    t.command("term " + args, ticks=1)
    new = [line for line in t.log() if line.startswith("GUI reserve") and line not in old]
    assert len(new) == 1, t.log()

    def closed():
        log = t.log()
        return new[0] in log and "GUI close " + new[0].split()[2] in log[log.index(new[0]):]

    t.step(kept)
    assert not closed(), t.log()[-4:]
    t.wait(closed, "the reserved tile of TERM " + args + " to close", ticks=seconds)
    assert not any(line == "GUI frame DESKTOP" for line in t.log())


def ended_first(t):
    """TERM now ends before the GUI reserves its tile: it runs once and gets no pane of any kind."""
    t.command("term now", ticks=3)
    log = t.log()
    assert log.count("NOWINDOW now") == 1, log
    assert not any(line.startswith("GUI open") and "TERM" in line for line in log), log
    # Only the first TERM, the probe in its tile, is left.
    assert t.tasks().count("TERM") == 1, t.tasks()


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "term.img"
        shutil.copyfile("build/gui-v2.img", disk)
        subprocess.run(["build/cons32-disk", disk, "put", "build/menu-probe", "/BIN/TERM"], check=True)
        with Machine("build/cons32-mcp", "build/kernel.c32n", disk, "--graphics", "v2") as m:
            t = Tiles(m)
            t.step(8)
            t.command("term")
            fills_tile(t)
            print("PASS fills_tile")
            split_resizes(t)
            print("PASS split_resizes")
            reservation_ends(t, "exit", 0, 3)
            assert "NOWINDOW exit" in t.log(), t.log()
            print("PASS reservation_task_ended")
            ended_first(t)
            print("PASS ended_first")
            reservation_ends(t, "late", 3, 4)
            print("PASS reservation_timeout")
    print("TERM fills a tile in MAIN, follows its tile's size and gives back a tile no window claims")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
