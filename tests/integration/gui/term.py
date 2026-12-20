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
from create_screen import DOWN, UP, bar_text, chars, glyphs, key, motion  # noqa: E402
from term_tile import Tiles  # noqa: E402

# The right half of the tiled pane area, which reaches the foot of the V2 screen, under its title row:
# 512 x 736, so 61 x 45 cells beside the scroll bar, which is 16 pixels wide at the right edge inside
# the margin.
LEFT, BODY_TOP, WIDTH, HEIGHT = 512, 32, 512, 736
MARGIN, BAR = 4, 16
# The wheel: a press and a release of button 6 for each notch up (spec/devices/mmio-v1.md).
WHEEL_UP = [0x03010006, 0x03000006]
# The colour probe's attributes (tests/integration/gui/term_colours.c), on console row 3.
ATTRS = [0x40, 0x71, 0xa2, 0xd3, 0x04, 0x35, 0x66, 0x97, 0xc8, 0xf9, 0x2a, 0x5b, 0x8c, 0xbd, 0xee, 0x1f, 0x90, 0xc1]
COLOUR_ROW = 3
# HID codes: C, V, left Ctrl and left Shift.
KEY_C, KEY_V, CTRL, SHIFT = 6, 25, 224, 225
# TERM's menus in DESKTOP's global bar, which tiled frames do not show: the app name from column 1,
# then File, Edit and View, each item on its row of the drop-down.
FILE, EDIT, VIEW = 6, 11, 16
CLOSE_ROW, COPY_ROW, PASTE_ROW, SMOOTH_ROW, CLASSIC_ROW = 1, 1, 2, 1, 2
# The status line TERM shows over the bottom of its body when its program has ended.
STATUS_H = 20
# The body of TERM's window on DESKTOP: 80 x 30 cells, the bar and the margins, rounded up to whole
# 8 x 16 cells (kit_window_open).
DESK_W, DESK_H = 664, 496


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


def cells(width, height):
    """The console TERM makes for a body of width by height pixels: whole cells inside the margin and
    beside the scroll bar, at least 1 x 1 and at most 128 x 64."""
    cols = (width - 2 * MARGIN - BAR) // 8
    rows = (height - 2 * MARGIN) // 16
    return max(1, min(128, cols)), max(1, min(64, rows))


# The tile console's rows above the one that holds the cursor after a program's last line: 44.
LIVE = cells(WIDTH, HEIGHT)[1] - 1


class Term(Tiles):
    # Where TERM's body is: its tile in MAIN, or its window on DESKTOP (place).
    left, top, height = LEFT, BODY_TOP, HEIGHT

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

    def size(self, console):
        """console's columns and rows, from console_list."""
        found = [(c["w"], c["h"]) for c in self.m.tool("console_list")["consoles"] if c["id"] == console]
        return found[0] if found else None

    def shown(self, count, left=LEFT, top=BODY_TOP):
        """The first four characters of TERM's first count text rows, read off the raster in the
        Classic font, as console_cells shows only the live grid."""
        rows = self.region(left + MARGIN, top + MARGIN, 32, 16 * count)
        return [glyphs(rows, 0, 16 * r, 4) for r in range(count)]

    def wheel(self, notches, x=LEFT + 200, y=BODY_TOP + 300):
        self.act(motion(x, y))
        for _ in range(notches):
            self.act(*WHEEL_UP)

    def cell(self, col, row):
        """The screen position of the middle of TERM's cell col, row."""
        return (self.left + MARGIN + 8 * col + 4, self.top + MARGIN + 16 * row + 8)

    def place(self, first):
        """Finds TERM's window on DESKTOP by its first text row, first in Classic: windows sit on whole
        cells, so the text starts 4 pixels into a cell. Sets left, top and height."""
        screen = self.region(0, 16, 1024, 752)
        for y in range(4, 752 - 16, 16):
            for x in range(4, 1024 - 8 * len(first), 8):
                if glyphs(screen, x, y, len(first)) == first:
                    self.left, self.top, self.height = x - MARGIN, 16 + y - MARGIN, DESK_H
                    return
        raise AssertionError(("no TERM window shows", first))

    def select(self, start, end):
        """A drag from cell start to cell end, each a (col, row)."""
        self.drag(self.cell(*start), self.cell(*end))
        self.step(2)

    def chord(self, code, char=None):
        """Ctrl+Shift and the key code, with char after the key's press as the desktop sends Ctrl-C."""
        events = [key(CTRL), key(SHIFT), key(code)] + ([0x07000000 | char] if char is not None else [])
        self.act(*events, key(code, False), key(SHIFT, False), key(CTRL, False), ticks=2)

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
    assert t.size(console) == cells(WIDTH, HEIGHT), t.size(console)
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


def gui_consoles(t):
    """The consoles the GUI owns: the rescue console and one for each text pane."""
    gui = t.task_ids("GUI")[0]
    return [c["id"] for c in t.m.tool("console_list")["consoles"] if c["owner"] == gui]


def term_kill_desktop(t):
    """The same for a TERM the desktop starts on DESKTOP, where it opens one floating window and no
    text pane of its own (no console of the GUI's, no GUI open line). DESKTOP opens a SHELL pane of
    its own when first shown."""
    t.command("frame DESKTOP")
    t.wait(lambda: "GUI frame DESKTOP" in t.log(), "the switch to DESKTOP")
    t.step(3)
    before = t.names()
    consoles = gui_consoles(t)
    t.command("term")
    task, console = t.term()
    t.wait(lambda: t.lines(console), "SHELL's prompt in TERM's console")
    t.step(2)
    assert gui_consoles(t) == consoles, ("TERM opened in a text pane", gui_consoles(t), consoles)
    assert not [line for line in t.log() if line.startswith("GUI open") and line.endswith("/BIN/TERM")], t.log()
    kill(t, task, before)


def term_colours(t, before):
    """18 attribute pairs, more than LIBKIT's 16 style slots: every block shows its pair's ink and
    every space its paper. A character ends the probe; File's Close ends TERM and frees its console."""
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
    close(t, task, 0, before)


def term_resize(t):
    """A split of TERM's tile gives it the upper half, 512 x 352, and the console follows; the close
    of the new pane gives the whole tile back. The console is never larger than 128 x 64, which this
    1024 x 768 screen cannot reach."""
    task, console = t.term()
    t.command("split")
    t.wait(lambda: t.size(console) == cells(WIDTH, 352), "the console to follow the split")
    t.command("close")
    t.wait(lambda: t.size(console) == cells(WIDTH, HEIGHT), "the console to follow the close")
    t.step(2)
    assert t.task_ids("TERM") == [task]
    _, pane, _ = friendly()
    bar = t.region(LEFT + WIDTH - MARGIN - BAR, BODY_TOP + 200, BAR, 1)[0]
    assert set(bar) != {pane}, ("no scroll bar at the right edge", bar.hex())


def term_history(t):
    """TERM --classic /BIN/NUMBERS prints L000 to L059 on a 45 row console, whose last row holds the
    cursor, so L000 to L015 scroll into history. The live rows, drawn as the console scrolled, show
    L016 to L059. Three wheel notches show 9 lines of history, L007 first, with the live rows below; a
    key returns to live output, L016 first. The bar's up arrow shows one line of history, L015, and a
    key returns again."""
    t.command("term --classic /BIN/NUMBERS")
    task, console = t.term()
    t.wait(lambda: "L059" in t.lines(console), "the probe's lines")
    t.step(3)
    assert t.shown(LIVE) == ["L%03d" % n for n in range(60 - LIVE, 60)], t.shown(LIVE)
    t.wheel(3)
    t.step(2)
    first = 60 - LIVE - 9
    assert t.shown(12) == ["L%03d" % n for n in range(first, first + 12)], t.shown(12)
    t.type("x")
    t.step(3)
    assert t.shown(1) == ["L%03d" % (60 - LIVE)], t.shown(1)
    t.click(LEFT + WIDTH - MARGIN - BAR // 2, BODY_TOP + MARGIN + 8, ticks=3)
    assert t.shown(2) == ["L%03d" % n for n in (59 - LIVE, 60 - LIVE)], t.shown(2)
    t.type("x")
    t.step(3)
    assert t.shown(1) == ["L%03d" % (60 - LIVE)], t.shown(1)
    return task, console


def term_flood_history(t, task, console, before):
    """200 lines arrive while history is shown: the first shown line is kept until it is the oldest of
    the 128 kept rows, then the view stays at the oldest, L088, every row whole and in order. A key
    shows the live rows, L216 to L259; q ends the probe, and File's Close TERM."""
    t.wheel(3)
    t.step(2)
    assert t.shown(1) == ["L%03d" % (60 - LIVE - 9)], t.shown(1)
    t.m.tool("console_send", id=console, events=chars("f"))
    t.wait(lambda: "L259" in t.lines(console), "the flood of 200 lines")
    t.step(3)
    rows = len(t.m.tool("console_cells", id=console)["lines"])
    oldest = 260 - LIVE - 128
    assert t.shown(rows) == ["L%03d" % n for n in range(oldest, oldest + rows)], t.shown(rows)
    assert t.task_ids("TERM") == [task]
    t.type("x")
    t.step(3)
    assert t.shown(LIVE) == ["L%03d" % n for n in range(260 - LIVE, 260)], t.shown(LIVE)
    t.m.tool("console_send", id=console, events=chars("q"))
    close(t, task, 0, before)


def term_tiny(t):
    """Six splits leave a 128 x 88 pane focused; TERM gets the right half of it, the least tile, 64 x 72
    under its title: a 5 x 4 console. TERM clamps a console to 1 x 1 at least and 128 x 64 at most,
    but neither limit is reachable on this 1024 x 768 desktop, whose least tile gives 5 x 4 and
    largest body 125 x 45, so they are not driven here."""
    for _ in range(6):
        t.command("split")
    t.step(4)
    before = t.names()
    t.command("term")
    task, console = t.term()
    t.wait(lambda: t.lines(console), "SHELL's prompt in the small TERM")
    t.wait(lambda: t.size(console) == cells(64, 72), "the console to fit the least tile")
    t.step(3)
    assert t.task_ids("TERM") == [task]
    kill(t, task, before)


def wait_line(t, console, line, what):
    t.wait(lambda: line in t.lines(console), what)


def typed(t, console, marker):
    """The characters the probe reported after its last line marker, as text."""
    lines = t.lines(console)
    start = len(lines) - lines[::-1].index(marker)
    return "".join(chr(int(line[2:])) for line in lines[start:] if line.startswith("C "))


def term_menus(t):
    """TERM --classic /BIN/KEYS on DESKTOP: the probe prints hi and READY. The global bar shows TERM's
    menus."""
    t.command("term --classic /BIN/KEYS")
    task, console = t.term()
    wait_line(t, console, "READY", "the input probe to start")
    t.step(3)
    t.place("hi")
    assert bar_text(t, 1, 19) == "Term File Edit View", bar_text(t, 1, 19)
    return task, console


def term_copy_paste(t, console):
    """A drag over hi and Ctrl+Shift+C put hi on the clipboard, as the probe reads it on p, and the
    C key and its character never reach the probe; Ctrl+Shift+V types hi to it. A drag from hi to
    READY and Edit's Copy put both lines, trimmed, on the clipboard, and Edit's Paste types them."""
    t.select((0, 0), (1, 0))
    paper = t.pixel(*t.cell(5, 0))
    corners = [t.pixel(x - 4, y - 8) for x, y in (t.cell(0, 0), t.cell(1, 0), t.cell(2, 0))]
    assert corners[0] != paper and corners[1] != paper and corners[2] == paper, ("hi not shown selected", corners)
    t.chord(KEY_C, 3)
    t.type("p")
    wait_line(t, console, "CLIP 2 hi", "the clipboard to hold hi")
    t.chord(KEY_V)
    t.wait(lambda: typed(t, console, "CLIP 2 hi") == "hi", "the paste of hi")
    eaten = ["K %x" % key(KEY_C), "K %x" % key(KEY_C, False), "C 3", "K %x" % key(KEY_V), "K %x" % key(KEY_V, False)]
    assert not set(eaten) & set(t.lines(console)), t.lines(console)
    assert "K %x" % key(CTRL) in t.lines(console), t.lines(console)
    t.select((0, 0), (4, 1))
    t.menu(EDIT, COPY_ROW)
    t.type("p")
    wait_line(t, console, "CLIP 8 hi", "the clipboard to hold both lines")
    t.menu(EDIT, PASTE_ROW)
    t.wait(lambda: typed(t, console, "READY") == "hi\nREADY", "the paste of both lines")


def term_select_follows(t, console):
    """A selection stays with its text: READY selected, then 50 lines of output scroll it into
    history, and Ctrl+Shift+C still copies READY."""
    shown = t.m.tool("console_cells", id=console)["lines"]
    assert shown[1] == "READY", shown
    t.select((0, 1), (4, 1))
    t.type("n")
    wait_line(t, console, "N49", "the probe's 50 lines")
    t.step(2)
    t.chord(KEY_C, 3)
    t.type("p")
    wait_line(t, console, "CLIP 5 READY", "the clipboard to hold READY")


def term_copy_flood(t, console):
    """A selection held while 200 lines scroll its first line out of history copies only what is
    kept: the 128 history rows and the live rows down to the release, first line N.., never more
    than history and the screen hold."""
    t.act(motion(*t.cell(0, 2)), DOWN)
    t.m.tool("console_send", id=console, events=chars("nnnnx"))
    t.wait(lambda: t.lines(console)[-1] == "C 120", "the probe's 200 lines")
    t.step(2)
    t.act(motion(*t.cell(3, 5)))
    t.act(UP, ticks=2)
    t.chord(KEY_C, 3)
    t.type("p")
    t.wait(lambda: any(line.startswith("HEAD ") for line in t.lines(console)), "the long clipboard's report")
    lines = t.lines(console)
    size = int(next(line for line in lines[::-1] if line.startswith("CLIP "))[5:])
    head = next(line for line in lines[::-1] if line.startswith("HEAD "))[5:]
    assert 128 * 4 <= size <= (128 + 30) * 81, size
    assert len(head) == 3 and head[0] == "N", head


def term_ctrl_c_passes(t, console):
    """Plain Ctrl+C reaches the probe: the C key's press and its character U+0003 (ruling R3)."""
    t.act(key(CTRL), key(KEY_C), 0x07000003, key(KEY_C, False), key(CTRL, False), ticks=2)
    wait_line(t, console, "C 3", "Ctrl+C's character to reach the probe")
    assert "K %x" % key(KEY_C) in t.lines(console), t.lines(console)


def inks(t):
    """The colours drawn in TERM's first two cells, hi."""
    return {p for row in t.region(t.left + MARGIN, t.top + MARGIN, 16, 16) for p in row}


def term_classic(t):
    """View's Smooth draws hi with the smooth font's shades and Classic with only ink and paper."""
    t.click(*t.cell(10, 0), ticks=2)  # a click selects nothing, so no cell is shown swapped
    t.menu(VIEW, SMOOTH_ROW)
    t.step(2)
    assert len(inks(t)) > 2, ("Smooth drew no shades", inks(t))
    t.menu(VIEW, CLASSIC_ROW)
    t.step(2)
    assert len(inks(t)) == 2, ("Classic drew more than ink and paper", inks(t))


def close(t, task, code, before, menu=False):
    """TERM's program has ended with code: the status line reads done and the code, and TERM stays,
    its console too, until File's Close (menu) or its pane's close ends TERM and frees the console."""
    console = t.console_of(task)
    text = "done %d" % code

    def done():
        return t.find(text, t.left, t.top + t.height - STATUS_H, 16, STATUS_H - 15) is not None

    t.wait(done, "the status line to read " + text)
    t.step(3)
    assert t.task_ids("TERM") == [task] and console is not None and t.console_of(task) == console, t.names()
    if menu:
        t.menu(FILE, CLOSE_ROW)
    else:
        t.command("close")
    t.wait(lambda: t.gone(before), "the close to end TERM")
    assert t.console_of(task) is None, t.m.tool("console_list")


def term_exit(t, task, before):
    """q ends the probe with exit code 3: the status line reads done 3 until File's Close."""
    t.type("q")
    close(t, task, 3, before, menu=True)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "term.img"
        shutil.copyfile("build/gui-v2.img", disk)
        subprocess.run(["build/cons32-disk", disk, "put", "build/term-colours", "/BIN/COLOURS"], check=True)
        subprocess.run(["build/cons32-disk", disk, "put", "build/term-lines", "/BIN/NUMBERS"], check=True)
        subprocess.run(["build/cons32-disk", disk, "put", "build/term-input", "/BIN/KEYS"], check=True)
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
            term_resize(t)
            print("PASS term_resize")
            term_kill(t, task, before)
            print("PASS term_kill")
            term_colours(t, before)
            print("PASS term_colours")
            task, console = term_history(t)
            print("PASS term_history")
            term_flood_history(t, task, console, before)
            print("PASS term_flood_history")
            term_tiny(t)
            print("PASS term_tiny")
            term_kill_desktop(t)
            print("PASS term_kill_desktop")
            before = t.names()
            task, console = term_menus(t)
            print("PASS term_menus")
            term_copy_paste(t, console)
            print("PASS term_copy_paste")
            term_select_follows(t, console)
            print("PASS term_select_follows")
            term_copy_flood(t, console)
            print("PASS term_copy_flood")
            term_ctrl_c_passes(t, console)
            print("PASS term_ctrl_c_passes")
            term_classic(t)
            print("PASS term_classic")
            term_exit(t, task, before)
            print("PASS term_exit")
    print("TERM runs a program on its own console, draws its cells and ends its task tree with it")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
