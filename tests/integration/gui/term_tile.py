# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""A LIBKIT window that fills a tile (system/gui/layout.HC PaneReserve): on gui-v2.img, which boots to
the tiled MAIN frame, the menu probe installed as /BIN/TERM is run from the command line. The frame
stays MAIN, the probe's window fills the right half of the screen under its title strip, a split of
its tile and the close of the new pane resize it, and it redraws at each size. A TERM that ends, or
that opens no window within 5 s, gives its reserved tile back, one that ends before its tile is
kept runs once and gets no pane, and closing a tile before its window comes ends its TERM.

The probe is started with smooth, so it draws "AAAA" in the smooth font and draws it again a few
times. Its tile is in MAIN, a tiled frame, whose lists run on the GPU as DESKTOP's do (ADR 0069): the
text shows the pool's shades, where the software path would show fg and bg only. A switch to DESKTOP
and back shows the tile as it was."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from lisp_demos import Machine  # noqa: E402
from create_screen import Desk, key  # noqa: E402
from draw import pooled  # noqa: E402

F10 = 67
# The tiled pane area is rows 1 to 47 of 16 pixels, down to the screen's foot on the V2 display; a
# split of the full MAIN pane gives the probe the right half, 64 columns, and its body is all but the
# title row.
LEFT, TOP, WIDTH, HEIGHT = 512, 16, 512, 752
# The probe's smooth "AAAA", white on black, at (8, 40) in its window's body.
SMOOTH = (LEFT + 8, TOP + 16 + 40, 32, 16)


class Tiles(Desk):
    def log(self):
        return self.lines(1)

    def command(self, text, ticks=2):
        """F10, then text and Return in the Run box, as console 1 gets it from the keyboard."""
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
    t.wait_printed(f"PLACE {WIDTH} {HEIGHT - 16}", "the probe to be resized to its tile's body")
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


def tiled_gpu(t):
    """The smooth text shows bg, three pool entries and fg: its lists ran on the GPU. The probe draws
    it again a few times, so lists come after the window has its texture."""
    t.wait_printed("SMOOTH DONE", "the probe to draw its smooth text again")
    t.step(2)
    drawn = t.region(*SMOOTH)
    assert pooled(drawn, 15, 0) is not None, ("smooth text in MAIN not drawn on the GPU", [r.hex() for r in drawn])


def tiled_switch(t):
    """DESKTOP and back to MAIN: the tile shows what it showed, the pool's shades too, from the
    texture the pane kept while DESKTOP was shown."""
    before = t.region(LEFT, TOP + 16, WIDTH, HEIGHT - 16)
    t.command("frame DESKTOP")
    t.wait(lambda: "GUI frame DESKTOP" in t.log(), "the switch to DESKTOP")
    t.step(4)
    t.command("frame MAIN")

    def back():
        log = t.log()
        return "GUI frame MAIN" in log[log.index("GUI frame DESKTOP"):]

    t.wait(back, "the switch back to MAIN")
    t.step(4)
    after = t.region(LEFT, TOP + 16, WIDTH, HEIGHT - 16)
    changed = [y for y in range(len(before)) if before[y] != after[y]]
    assert not changed, ("the tile did not come back intact", changed[:8])


def split_resizes(t):
    face = t.face()
    t.command("split")
    # The split keeps the first 23 of the tile's 47 rows: a 368 pixel tile, a 352 pixel body.
    t.wait_printed("PLACE 512 352", "the split to reach the probe as a resize")
    t.step(2)
    assert t.pixel(LEFT + WIDTH - 4, TOP + 368 - 4) == face
    assert t.pixel(LEFT + WIDTH - 4, TOP + 368 + 40) != face
    before = t.printed().count(f"PLACE {WIDTH} {HEIGHT - 16}")
    t.command("close")
    t.wait(lambda: t.printed().count(f"PLACE {WIDTH} {HEIGHT - 16}") > before, "the close to give the probe its tile back")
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
    log = t.log()
    assert "GUI frame DESKTOP" not in log[log.index(new[0]):], log


def ended_first(t):
    """TERM now ends before the GUI reserves its tile: it runs once and gets no pane of any kind."""
    t.command("term now", ticks=3)
    log = t.log()
    assert log.count("NOWINDOW now") == 1, log
    assert not any(line.startswith("GUI open") and "TERM" in line for line in log), log
    # Only the first TERM, the probe in its tile, is left.
    assert t.tasks().count("TERM") == 1, t.tasks()


def reserved_close(t):
    """A reserved tile closed by hand before its window comes ends its TERM, which would otherwise
    open its window later on DESKTOP."""
    old = [line for line in t.log() if line.startswith("GUI reserve")]
    t.command("term late", ticks=1)
    new = [line for line in t.log() if line.startswith("GUI reserve") and line not in old]
    assert len(new) == 1, t.log()
    assert t.tasks().count("TERM") == 2, t.tasks()
    t.command("close", ticks=1)
    t.wait(lambda: t.tasks().count("TERM") == 1, "the close to end the reserved tile's TERM", ticks=4)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "term.img"
        shutil.copyfile("build/gui-v2.img", disk)
        subprocess.run(["build/cons32-disk", disk, "write", "build/menu-probe", "/BIN/TERM"], check=True)
        with Machine("build/cons32-mcp", "build/kernel.c32n", disk, "--graphics", "v2") as m:
            t = Tiles(m)
            t.step(8)
            t.command("term smooth")
            fills_tile(t)
            print("PASS fills_tile")
            tiled_gpu(t)
            print("PASS tiled_gpu")
            tiled_switch(t)
            print("PASS tiled_switch")
            split_resizes(t)
            print("PASS split_resizes")
            reservation_ends(t, "exit", 0, 3)
            assert "NOWINDOW exit" in t.log(), t.log()
            print("PASS reservation_task_ended")
            ended_first(t)
            print("PASS ended_first")
            reserved_close(t)
            print("PASS reserved_close")
            reservation_ends(t, "late", 3, 4)
            print("PASS reservation_timeout")
    print("TERM fills a tile in MAIN, follows its tile's size and gives back a tile no window claims")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
