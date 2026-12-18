# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""TERM (system/term), the LIBKIT terminal, on gui-v2.img, which boots to the tiled MAIN frame: term on
the desktop's command line opens it in the right half (system/gui/commands.HC CommandTerm).

TERM's console is found as the console whose owner is TERM's task (console_list), and read with
console_cells. Its window's body starts under the tile's title row; the text starts 4 pixels in."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from lisp_demos import Machine  # noqa: E402
from create_screen import chars  # noqa: E402
from term_tile import Tiles  # noqa: E402

# The right half of the tiled pane area, under its title row: 512 x 688, so 63 x 42 cells.
LEFT, BODY_TOP, WIDTH, HEIGHT = 512, 32, 512, 688
MARGIN = 4
# The colour probe's attributes (tests/integration/gui/term_colours.c), on console row 3.
ATTRS = [0x40, 0x71, 0xa2, 0xd3, 0x04, 0x35, 0x66, 0x97, 0xc8, 0xf9, 0x2a, 0x5b, 0x8c, 0xbd, 0xee, 0x1f, 0x90, 0xc1]
COLOUR_ROW = 3


def friendly():
    """The Friendly theme's console colour map and toolkit roles, from its file."""
    values = {}
    for line in Path("system/themes/FRIENDLY.THM").read_text().splitlines():
        if "=" in line and not line.startswith("#"):
            key, value = line.split("=", 1)
            values[key] = value
    return [int(v) for v in values["textmap"].split()], int(values["role.pane"]), int(values["role.pane_ink"])


def ink(attr):
    """TERM's colours for attr (system/term/ink.c): the map, and the contrast rule on palette indices."""
    textmap, pane, pane_ink = friendly()
    fg, bg = textmap[attr & 15], textmap[attr >> 4]
    if fg == bg:
        fg = next((c for c in (textmap[7], textmap[0], pane_ink, pane) if c != bg), None)
        fg = fg if fg is not None else next(i for i in range(16) if i != bg)
    return fg, bg


class Term(Tiles):
    def task_ids(self, name):
        return [t["id"] for t in self.m.tool("task_list")["tasks"] if t["name"] == name]

    def names(self):
        return sorted(self.tasks())

    def console_of(self, task):
        """The id of the console task owns, or None."""
        for console in self.m.tool("console_list")["consoles"]:
            if console["owner"] == task:
                return console["id"]
        return None

    def term(self):
        """TERM's task id and its console's id, once both exist."""
        found = {}

        def up():
            ids = self.task_ids("TERM")
            found["task"] = ids[0] if len(ids) == 1 else None
            found["console"] = self.console_of(found["task"]) if found["task"] else None
            return found["console"] is not None

        self.wait(up, "TERM to start and make its console")
        return found["task"], found["console"]

    def type(self, text):
        for i in range(0, len(text), 5):
            self.act(*chars(text[i:i + 5]), ticks=1)

    def gone(self, before):
        """TERM has ended and the tasks are those before it started."""
        return not self.task_ids("TERM") and self.names() == before


def term_shell(t, before):
    """term runs SHELL in a TERM window: a typed command's output is in TERM's console, the margin
    shows the body colour and the text area shows text."""
    t.command("term")
    task, console = t.term()
    t.wait(lambda: t.lines(console), "SHELL's prompt in TERM's console")
    # The console starts at the tile's size, so SHELL's banner is on its first row.
    size = [(c["w"], c["h"]) for c in t.m.tool("console_list")["consoles"] if c["id"] == console]
    assert size == [((WIDTH - 2 * MARGIN) // 8, (HEIGHT - 2 * MARGIN) // 16)], size
    assert t.m.tool("console_cells", id=console)["lines"][0].startswith("CONS-32 shell"), t.lines(console)
    t.type("ver\n")
    t.wait(lambda: any(line.startswith("CONS-32 shell") for line in t.lines(console)), "ver's output in TERM")
    t.step(2)
    _, pane, _ = friendly()
    body = t.region(LEFT, BODY_TOP, WIDTH, HEIGHT)
    margins = [body[y][x] for y in range(MARGIN) for x in range(0, WIDTH, 7)]
    margins += [body[y][x] for y in range(0, HEIGHT, 5) for x in list(range(MARGIN)) + [WIDTH - 1 - i for i in range(MARGIN)]]
    margins += [body[HEIGHT - 1 - y][x] for y in range(MARGIN) for x in range(0, WIDTH, 7)]
    assert set(margins) == {pane}, ("the margin is not the body colour", sorted(set(margins)), pane)
    text = {body[y][x] for y in range(MARGIN, HEIGHT - MARGIN) for x in range(MARGIN, WIDTH - MARGIN)}
    assert len(text) > 1, ("no text drawn in TERM", text)
    return task


def kill(t, task, before):
    """Kills task from the boot SHELL; within 3 s TERM is gone and the tasks are those before it."""
    t.m.tool("console_send", id=t.shell, events=chars("kill %d\n" % task))
    try:
        t.wait(lambda: t.gone(before), "TERM and its SHELL to end", ticks=3)
    except AssertionError as failure:
        raise AssertionError((failure, "tasks", t.names(), "before", before)) from None
    t.step(3)
    assert t.names() == before, (t.names(), before)


def term_kill(t, task, before):
    """TERM killed from the boot SHELL: its SHELL and everything it started end too, so no SHELL is
    left on console 1, and the task list is what it was before TERM started."""
    kill(t, task, before)


def term_kill_desktop(t):
    """The same for a TERM the desktop starts on DESKTOP, where it opens a floating window. DESKTOP
    opens a SHELL pane of its own when first shown."""
    t.command("frame DESKTOP")
    t.wait(lambda: "GUI frame DESKTOP" in t.log(), "the switch to DESKTOP")
    t.step(3)
    before = t.names()
    t.command("term")
    task, console = t.term()
    t.wait(lambda: t.lines(console), "SHELL's prompt in TERM's console")
    kill(t, task, before)


def term_colours(t, before):
    """18 attribute pairs, more than LIBKIT's 16 style slots: every block shows its pair's ink and
    every space its paper. A character ends the probe, which ends TERM and frees its console."""
    pairs = {ink(a) for a in ATTRS}
    assert len(pairs) >= 17, pairs
    t.command("term /BIN/COLOURS")
    task, console = t.term()
    t.wait(lambda: "COLOURS" in t.lines(console), "the colour probe to print")
    t.step(3)
    assert t.m.tool("console_cells", id=console)["lines"][0] == "COLOURS", "the probe did not start at the top"
    y = BODY_TOP + MARGIN + 16 * COLOUR_ROW
    rows = t.region(LEFT + MARGIN, y, 16 * len(ATTRS), 16)
    wrong = []
    for i, attr in enumerate(ATTRS):
        fg, bg = ink(attr)
        got = (rows[8][16 * i + 4], rows[8][16 * i + 12])
        if got != (fg, bg):
            wrong.append((hex(attr), got, (fg, bg)))
    assert not wrong, ("cells not in their attribute's colours", wrong)
    t.type("q")
    t.wait(lambda: t.gone(before), "TERM to end with its program")
    assert t.console_of(task) is None, t.m.tool("console_list")


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "term.img"
        shutil.copyfile("build/gui-v2.img", disk)
        subprocess.run(["build/cons32-disk", disk, "put", "build/term-colours", "/BIN/COLOURS"], check=True)
        with Machine("build/cons32-mcp", "build/kernel.c32n", disk, "--graphics", "v2") as m:
            t = Term(m)
            t.step(8)
            before = t.names()
            # The boot SHELL's console, from the GUI's log before it scrolls.
            shells = [int(line.split()[3]) for line in t.log() if line.startswith("GUI open") and line.endswith("/BIN/SHELL")]
            assert len(shells) == 1, t.log()
            t.shell = shells[0]
            task = term_shell(t, before)
            print("PASS term_shell")
            term_kill(t, task, before)
            print("PASS term_kill")
            term_colours(t, before)
            print("PASS term_colours")
            term_kill_desktop(t)
            print("PASS term_kill_desktop")
    print("TERM runs a program on its own console, draws its cells and ends its task tree with it")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
