# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Windows without images (gui.v1 type 25, drawable_client.c), on V2. The desktop and LIBGUI refuse what
needs an image. The picture the probe's lists draw, whose text mixes both fonts, must equal the one it
makes itself and presents once it has asked for images. A resized window is plain where its first list
draws nothing, and right after many resizes without a pause. The picture is back after a full-screen
program. Windows of programs that end or fault leave no memory taken."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from desk_shell import boot_shell  # noqa: E402
from lisp_demos import Machine  # noqa: E402
from compact_bench import CLOCK, IMAGE, settle  # noqa: E402
from create_screen import Desk  # noqa: E402
from menus import command, gui_log, park  # noqa: E402
from surface import PROBE as AT, ran  # noqa: E402
from window_limit import tapped  # noqa: E402
from window_loan import consoles  # noqa: E402
from window_room import borrowed  # noqa: E402

BUILD = Path("build")
W, H, SMALL_W, SMALL_H, CORNER = 192, 160, 160, 128, 24
CORNER_INK = 9
RANGE_KIB, ROUNDS = 20, 7


def picture(m, w=W, h=H):
    park(m)
    return [bytes(row) for row in Desk(m).region(*AT, w, h)]


def said(m, console, start, count=1):
    for _ in range(80):
        lines = [line for line in m.tool("console_cells", id=console)["lines"] if line.startswith("DRAW")]
        found = [line for line in lines if line.startswith(start)]
        if len(found) >= count:
            settle(m, 2)
            return found[-1]
        m.step(CLOCK // 4)
    raise AssertionError((start, lines, gui_log(m)[-8:]))


class Probe:
    def __init__(self, m, console):
        self.m, self.console, self.counts = m, console, {}

    def order(self, letter):
        """Gives the order, which must succeed. Returns how many exposes the probe had answered."""
        self.counts[letter] = self.counts.get(letter, 0) + 1
        self.m.tool("console_send", id=self.console, text=letter)
        result, exposed = said(self.m, self.console, f"DRAW {letter}", self.counts[letter]).split()[2:]
        assert result == "0", (letter, result, gui_log(self.m)[-8:])
        return int(exposed)


def cornered(m, probe, before):
    """After a resize, whose first list fills only a corner, the rest is the theme's body colour."""
    exposed = [probe.order(letter) for letter in "sc"]
    rows = picture(m)
    plain = rows[H - 1][0]
    assert rows[0][:CORNER] == bytes([CORNER_INK]) * CORNER
    for y, row in enumerate(rows):
        left = CORNER if y < CORNER else 0
        assert row[left:] == bytes([plain]) * (W - left), ("not plain", y, row)
    assert exposed[-1] == before, "a resized window was asked for more than its own first list"


def compared(m, probe):
    """The picture by lists and then as presented, in both sizes."""
    for size, shape in (("s", (SMALL_W, SMALL_H)), ("b", (W, H))):
        probe.order(size)
        probe.order("d")
        lists = picture(m, *shape)
        assert len(set(b"".join(lists))) > 4, "nothing is drawn"
        yield size, shape, lists


def drawn(m):
    console = boot_shell(m.tool, lambda: settle(m, 1))
    m.tool("console_send", id=console, text="/WORK/DRAW\n")
    assert said(m, console, "DRAW CHECKS") == "DRAW CHECKS 0"
    probe = Probe(m, console)
    assert probe.order("d") == 0, "the window was asked for before its first list"
    whole = picture(m)
    print("PASS drawn_at_once")
    cornered(m, probe, 0)
    print("PASS plain_after_a_resize")
    pictures = list(compared(m, probe))
    assert pictures[-1][2] == whole
    probe.order("r")
    assert picture(m) == whole, "the picture is wrong after many resizes"
    others = consoles(m)
    command(m, "shell")
    settle(m, 3)
    m.tool("console_send", id=(consoles(m) - others).pop(), text="/DEMO/AFTERGLOW\n")
    borrowed(m)
    settle(m, 4)
    tapped(m, 3, 1)  # the probe's button, between the shells'
    assert picture(m) == whole, "the picture did not come back after the full-screen program"
    assert probe.order("d") > 0
    print("PASS after_a_full_screen_program")
    for size, shape, lists in pictures:
        probe.order(size)
        probe.order("p")
        assert picture(m, *shape) == lists, ("lists and pixels differ", shape)
        probe.order("l")
        assert picture(m, *shape) == lists, ("lists over images differ", shape)
    print("PASS as_presented")
    m.tool("console_send", id=console, text="q")
    settle(m, 2)
    assert not [line for line in gui_log(m) if "error" in line], gui_log(m)[-12:]


def used(m, console):
    """The KiB of the page pool in use."""
    return int([line for line in ran(m, console, "mem") if line.startswith("Page pool")][0].split()[2])


def left_behind(m):
    """More windows than there are slots, from programs that never close one. Were the
    range of each that ended, or of each that faulted, kept, that would be more memory than the lines printed
    here take in the terminal."""
    console = boot_shell(m.tool, lambda: settle(m, 1))
    ran(m, console, "/WORK/DRAW leak")
    before = used(m, console)
    for n in range(ROUNDS):
        assert ran(m, console, "/WORK/DRAW leak") == ["DRAW LEFT 0"], n
        printed = ran(m, console, "/WORK/DRAW trap")
        assert printed[0] == "DRAW LEFT 0" and "TRAP" in printed[1], (n, printed)
    after = used(m, console)
    assert after - before < ROUNDS * RANGE_KIB, (before, after)


def main():
    with tempfile.TemporaryDirectory() as directory:
        image = Path(directory) / "drawable.img"
        shutil.copyfile(IMAGE, image)
        subprocess.run([BUILD / "aevum-disk", image, "put", BUILD / "drawable-probe", "/WORK/DRAW"], check=True)
        for check in (drawn, left_behind):
            if len(sys.argv) > 1 and check.__name__ not in sys.argv[1:]:
                continue
            with Machine(BUILD / "aevum-mcp", BUILD / "kernel.c32n", image, "--disk-volatile",
                         "--graphics", "v2") as m:
                settle(m, 8)
                check(m)
            print("PASS", check.__name__)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
