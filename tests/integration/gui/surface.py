# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Surfaces and shapes on DESKTOP (gui.v1 types 22 to 24, surface_client.c), on V2. The probe's lines,
shapes and pixmap drawn by the GPU must equal the picture its own list executor made, and must do so again
after a surface is freed and another loaded within a step, after a full-screen program has had the
display and after a theme change, which gives the disabled stock icons the new theme's colour. Programs
that end or fault without closing leave nothing behind. A surface that loses its video memory to large
windows is drawn as before."""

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
from window_limit import pictures, tapped  # noqa: E402
from window_loan import consoles  # noqa: E402
from window_room import borrowed  # noqa: E402

BUILD = Path("build")
W, H, SHAPES_H = 192, 160, 112
PAPER = 6
SEARCH = (128, 32, 896, 704)
PROBE = (256, 160)  # where the cascade puts the first window after the boot shell


def output(m, console):
    return [line for line in m.tool("console_cells", id=console)["lines"] if line.startswith("SURF")]


def said(m, console, start, count=1):
    for _ in range(80):
        found = [line for line in output(m, console) if line.startswith(start)]
        if len(found) >= count:
            settle(m, 2)
            park(m)
            return found[-1]
        m.step(CLOCK // 4)
    raise AssertionError((start, m.tool("console_cells", id=console)["lines"][-8:], gui_log(m)[-8:]))


def ran(m, console, line):
    """Runs line in the shell: what it printed, once the prompt is back."""
    m.tool("console_send", id=console, text=line + "\n")
    for _ in range(40):
        settle(m, 1)
        lines = [text for text in m.tool("console_cells", id=console)["lines"] if text]
        if lines[-1] == "/>" and "/> " + line in lines:
            return lines[len(lines) - lines[::-1].index("/> " + line):-1]
    raise AssertionError((line, lines))


def ordered(m, console, letter, start):
    count = len([line for line in output(m, console) if line.startswith(start)])
    m.tool("console_send", id=console, text=letter)
    return said(m, console, start, count + 1)


def body(m):
    """Where the probe's window is: the slot the log opened last, by the desktop's cascade."""
    rows = Desk(m).region(*SEARCH)
    marker = bytes([9] * 62)  # the top of the probe's frame, at (2, 2)
    for y, row in enumerate(rows):
        x = bytes(row).find(marker)
        if x >= 0:
            return SEARCH[0] + x - 2, SEARCH[1] + y - 2
    raise AssertionError("the probe's frame does not show")


def picture(m, at):
    return [bytes(row) for row in Desk(m).region(*at, W, H)]


def icons_shown(rows):
    """Icon 2, icon 2 disabled and icon 3 without its first 5 columns and 3 rows. Returns the disabled
    icon's colour."""
    atlas = (BUILD / "TOOLBAR.ICN").read_bytes()[4:]
    icon = [[atlas[256 * i + 16 * y:][:16] for y in range(16)] for i in range(4)]
    for y in range(16):
        assert list(rows[120 + y][8:24]) == [c or PAPER for c in icon[2][y]], ("icon", y, rows[120 + y][8:24])
    for y in range(13):
        assert list(rows[123 + y][61:72]) == [c or PAPER for c in icon[3][y + 3][5:]], ("cut icon", y)
    inked = {rows[120 + y][32 + x] for y in range(16) for x in range(16) if icon[2][y][x] and not (x + y) & 1}
    other = {rows[120 + y][32 + x] for y in range(16) for x in range(16) if not icon[2][y][x] or (x + y) & 1}
    assert len(inked) == 1 and other == {PAPER}, ("disabled icon", inked, other)
    return inked.pop()


def same(got, want, what):
    wrong = [(x, y, got[y][x], want[y][x]) for y in range(SHAPES_H) for x in range(W) if got[y][x] != want[y][x]]
    assert not wrong, (what, len(wrong), wrong[:12])


def drawn(m, console, at, want, what):
    """The probe draws twice: a window's first list after its texture is lost runs in software."""
    for _ in range(2):
        assert ordered(m, console, "d", "SURF d") == "SURF d 0"
    rows = picture(m, at)
    same(rows, want, what)
    return icons_shown(rows)


def surfaces(m):
    console = boot_shell(m.tool, lambda: settle(m, 1))
    m.tool("console_send", id=console, text="/WORK/SURF\n")
    said(m, console, "SURF REF")
    assert said(m, console, "SURF CHECKS") == "SURF CHECKS 0 21 1 0 0", output(m, console)
    at = body(m)
    want = picture(m, at)
    dark = drawn(m, console, at, want, "drawn")
    print("PASS drawn_as_the_reference")
    assert ordered(m, console, "t", "SURF t") == "SURF t 0"
    same(picture(m, at), want, "turnover")
    print("PASS freed_within_a_step")
    others = consoles(m)
    command(m, "shell")
    settle(m, 3)
    m.tool("console_send", id=(consoles(m) - others).pop(), text="/DEMO/AFTERGLOW\n")
    borrowed(m)
    settle(m, 4)
    tapped(m, 3, 1)  # the probe's button, between the shells'
    assert drawn(m, console, at, want, "after the loan") == dark
    print("PASS after_a_full_screen_program")
    command(m, "theme WORK")
    settle(m, 4)
    assert drawn(m, console, at, want, "after the theme") != dark, dark
    print("PASS theme_reaches_disabled_icons")
    m.tool("console_send", id=console, text="q")
    settle(m, 2)
    assert not [line for line in gui_log(m) if "error" in line], gui_log(m)[-12:]


def left_behind(m):
    """Forty-eight surfaces, more than the desktop holds, from programs that never free one."""
    console = boot_shell(m.tool, lambda: settle(m, 1))
    for n in range(3):
        assert ran(m, console, "/WORK/SURF leak") == ["SURF LEFT"], n
        printed = ran(m, console, "/WORK/SURF trap")
        assert printed[0] == "SURF LEFT" and "TRAP" in printed[1], (n, printed)


def big_shown(m, at):
    """The probe's part of its 1024 x 1024 surface, from (500, 500), each row one further along."""
    rows = picture(m, at)
    return all(rows[y] == bytes(16 + (500 + x + (500 + y) % 97) % 97 for x in range(W)) for y in range(H))


def dropped(m):
    return [line for line in gui_log(m) if line.startswith("GUI surfaces dropped")]


def short_of_memory(m):
    """The probe's 1 MiB leaves video memory before any window's picture does, and is then drawn from the
    desktop's copy."""
    console = boot_shell(m.tool, lambda: settle(m, 1))
    m.tool("console_send", id=console, text="/WORK/SURF big &\n")
    settle(m, 4)
    park(m)
    at = PROBE
    assert big_shown(m, at), "the surface is not at the probe's window"
    count = 0
    while not dropped(m):
        m.tool("console_send", id=console, text="/BIN/TERM --size 800x640 &\n")
        settle(m, 4)
        count += 1
        assert count < 10, gui_log(m)[-12:]
    assert not pictures(m, "dropped"), gui_log(m)[-12:]
    tapped(m, count + 2, 1)
    settle(m, 2)
    assert big_shown(m, at), "the surface is not drawn from memory as it was"
    assert not [line for line in gui_log(m) if "error" in line], gui_log(m)[-12:]


def main():
    with tempfile.TemporaryDirectory() as directory:
        image = Path(directory) / "surface.img"
        shutil.copyfile(IMAGE, image)
        subprocess.run([BUILD / "aevum-disk", image, "put", BUILD / "surface-probe", "/WORK/SURF"], check=True)
        for check in (surfaces, left_behind, short_of_memory):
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
