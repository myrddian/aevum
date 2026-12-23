# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""CREATE draws the same screens with draw lists as with pixels. Three replays run twice each, once with
CREATE's window forced to pixels (create -pixels) and once drawing with lists, and the studio's
window (palette indices) must be equal at every checkpoint:

- on create test c: hover, a tooltip, code clicks and the wheel, the tree, the map and tabs;
- on a seeded 120-line project LONG, whose whole view takes more than one 16 KiB list: the wheel,
  keys, Page Down and the scroll bar, then a tooltip over the code view while it scrolls, Select All
  and a resize between two wheel notches, with scrolling keys sent alongside the resize. Last, a
  Build that fails marks the error's line among lines in syntax colours, under Select All and after;
- on create test hc: the map, tiles and sprites through painting, imports, a loan and a change of
  project, which the lists draw from surfaces.

Two checkpoints follow the desktop through losing what it drew with lists, which it recovers by
posting the expose event: after the project's game borrowed the display and gave it back (a loan),
and after the shell's window covered the code view while it scrolled, then CREATE was raised.

The six runs are independent machines and run side by side, as far as machine_slots.py lets them. The
desktop logs a window's first list ("GUI lists <slot>"), which the runs with lists must show for CREATE
and those in pixels must not, so the comparison is never between two runs in pixels. The boot TERMs'
own lines are left out."""

from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "integration" / "gui"))

from lisp_demos import Machine  # noqa: E402
from machine_slots import slot  # noqa: E402
from create_screen import BODY, CTRL, ENTER, Desk, chars, key, motion, tap  # noqa: E402
from create_code import BAR_W, VIEW_Y, cell, park  # noqa: E402
from create_frame import DIVIDER, first  # noqa: E402
from create_views import PROJECT, VIEW, Map, choose, tile_at, tree_open  # noqa: E402
import create  # noqa: E402

WHEEL_DOWN, WHEEL_UP = 0x03010007, 0x03010006
BUILD = 31
DOWN_KEY, PAGE_DOWN, KEY_A = 81, 78, 4
X, Y, W, H = BODY
# The toolbar's last button, Split, after ten buttons and three separators: its tooltip shows below
# the pointer, over the top of the code view.
SPLIT = (X + 2 + 10 * 24 + 3 * 8 + 12, Y + 14)
# The sizing control on the title row, 84 pixels from the window's right edge.
SIZER = (X + W - 84, Y - 8)
# The System corner's gear, and its items for the shell's window and CREATE's, the first two windows
# under the two themes and a separator; and a point of the code view right of the shell's window,
# which spans x 144 to 711 and y 96 to 455 when raised.
GEAR, SHELL_TASK, CREATE_TASK = (1004, 8), (1000, 72), (1000, 88)
UNCOVERED = (850, VIEW_Y + 100)


class Replay(Desk):
    def __init__(self, machine):
        super().__init__(machine)
        self.screens = []

    def checkpoint(self, name, ticks=6, parked=True):
        if parked:
            park(self)
        self.step(ticks)
        rows = self.region(X, Y, W, H)
        self.screens.append((name, b"".join(bytes(r) for r in rows)))

    def wheel(self, word, times=1):
        self.push(motion(X + 500, VIEW_Y + 100))
        for _ in range(times):
            self.push(word, word & ~0x10000)
            self.step(1)
        self.step(2)


def same_screen(d):
    d.checkpoint("launch")
    d.push(motion(X + 14, Y + 14))
    d.checkpoint("hover-tooltip", parked=False)
    d.push(motion(X + 38, Y + 14))
    d.checkpoint("next-button", parked=False)
    d.push(motion(X + 600, VIEW_Y + 200))
    d.checkpoint("left-bar", parked=False)
    x, y = cell(10, 16)
    d.click(x + 2, y + 6)
    d.checkpoint("code-click")
    d.push(motion(X + 500, VIEW_Y + 100), WHEEL_DOWN, WHEEL_DOWN & ~0x10000)
    d.push(WHEEL_DOWN, WHEEL_DOWN & ~0x10000)
    d.checkpoint("code-wheel")
    loan(d)
    found = d.find("Map", X, Y + 28, 120, 16 * 11)
    d.click(found[0] + 4, found[1] + 8)
    d.checkpoint("tree-select")
    d.act(*tap(ENTER))
    d.checkpoint("tree-open")
    d.menu(VIEW, 1)
    d.step(10)
    mp = Map(d)
    mp.swatch(1)
    d.checkpoint("swatch", parked=False)
    mp.click(4, 2)
    d.checkpoint("map-click", parked=False)
    mp.stroke((2, 5), (7, 5))
    d.checkpoint("map-stroke", parked=False)
    d.act(*chars("z"))
    d.checkpoint("map-undo")
    found = d.find("Sprites 0", X, Y + 28, 120, 16 * 11)
    d.click(found[0] + 4, found[1] + 8)
    d.act(*tap(ENTER))
    d.checkpoint("sprites-open")


def scroll_screen(d):
    d.checkpoint("launch")
    d.wheel(WHEEL_DOWN, 45)
    d.checkpoint("wheel-end-1")
    d.wheel(WHEEL_UP)
    d.checkpoint("wheel-up-1")
    d.wheel(WHEEL_UP, 3)
    d.checkpoint("wheel-up-3")
    d.wheel(WHEEL_DOWN)
    d.checkpoint("wheel-down-1")
    d.wheel(WHEEL_UP, 45)
    d.checkpoint("wheel-top")
    x, y = cell(5, 3)
    d.click(x, y + 6)
    for _ in range(40):
        d.act(*tap(DOWN_KEY), ticks=1)
    d.checkpoint("down-40")
    d.act(*chars("x"))
    d.checkpoint("typed-after-scroll")
    d.act(*tap(PAGE_DOWN))
    d.checkpoint("page-down")
    output_y = Y + 28 + first(H - 44, 780) + DIVIDER
    arrow = (X + W - BAR_W // 2, output_y - DIVIDER - 8)
    track = (X + W - BAR_W // 2, output_y - DIVIDER - BAR_W - 4)
    d.wheel(WHEEL_UP, 45)
    d.checkpoint("wheel-top-2")
    d.click(*arrow, ticks=2)
    d.click(*arrow, ticks=2)
    d.checkpoint("bar-arrow")
    d.click(*track, ticks=2)
    d.checkpoint("bar-track")
    d.wheel(WHEEL_DOWN, 45)
    d.checkpoint("wheel-end")
    covered(d)
    review(d)
    build_error(d)


def art_screen(d):
    """The map and the art, which the lists draw from surfaces: many cells painted since the map was last
    pictured, the display lent and returned with the map shown, tiles and a sprite imported over loaded
    ones, and another project's art after this one's."""
    d.menu(VIEW, 1)
    d.step(10)
    mp = Map(d)
    d.checkpoint("map")
    mp.swatch(5)
    for row in (2, 4, 6, 8):
        mp.stroke((1, row), (18, row))
    d.checkpoint("map-painted")
    mp.swatch(3)
    d.checkpoint("map-pictured-again")
    mp.click(9, 9)
    mp.swatch(1)
    d.checkpoint("map-painted-over")
    loan(d)
    d.menu(PROJECT, 2)
    choose(d, "/WORK/T.TIL")
    d.checkpoint("map-tile-imported")
    d.menu(VIEW, 1)
    d.step(10)
    d.checkpoint("map-unsplit")
    tree_open(d, "Tiles")
    d.checkpoint("tiles")
    d.click(tile_at(7)[0] + 18, tile_at(7)[1] + 18)
    d.menu(PROJECT, 2)
    choose(d, "/WORK/T.TIL")
    d.checkpoint("tiles-imported")
    tree_open(d, "Sprites 0")
    d.checkpoint("sprites")
    d.menu(PROJECT, 1)
    choose(d, "/WORK/PIXEL.SPR")
    d.checkpoint("sprites-imported")
    d.menu(create.FILE, 4)
    d.step(10)
    d.menu(create.FILE, 2)
    choose(d, "/WORK/LONG")
    d.wait(lambda: d.find("LONG", X, Y + 28, 120, 16), "LONG to open", ticks=80)
    for part in ("Map", "Tiles", "Sprites 0"):
        tree_open(d, part)
        d.checkpoint("other-" + part.split()[0].lower())


def width(d, pixels):
    for _ in range(24):
        d.m.step(25_000_000)
        if d.m.tool("video_inspect")["width"] == pixels:
            return
    raise AssertionError((pixels, d.lines(1)[-4:]))


def loan(d):
    """Review Focus 2: the MAIN frame's shell runs TUNNEL, which borrows the display over CREATE until
    q gives it back. The loan overwrites video memory, so the desktop posts the expose event and the
    window is drawn again from its client."""
    d.m.tool("console_send", id=3, text="run tunnel\n")
    width(d, 640)
    d.push(0x07000071)
    width(d, 1024)
    assert any(line.startswith("GUI returned ") for line in d.lines(1)), d.lines(1)[-4:]
    d.checkpoint("after-loan", ticks=10)


def covered(d):
    """Review Focus 5: the shell's window covers most of the code view, which scrolls under it, and
    CREATE is raised again."""
    d.click(*GEAR)
    d.click(*SHELL_TASK, ticks=3)
    d.push(motion(*UNCOVERED))
    for word in (WHEEL_UP, WHEEL_UP, WHEEL_UP, WHEEL_DOWN):
        d.push(word, word & ~0x10000)
        d.step(1)
    d.click(*GEAR)
    d.click(*CREATE_TASK, ticks=3)
    d.checkpoint("uncovered")


def review(d):
    """The draw plan's Review Focus: an overlay over a scrolling view, a step that takes more than one
    list, and scrolls queued around a resize."""
    d.wheel(WHEEL_UP, 45)
    x, y = cell(1, 3)
    d.click(x, y + 6)
    for _ in range(45):
        d.act(*tap(DOWN_KEY), ticks=1)
    d.act(motion(*SPLIT), ticks=8)
    d.checkpoint("tooltip", parked=False)
    # The view takes the wheel only under the pointer, which is on the toolbar: the notch does nothing
    # there, and the Down keys at the view's foot scroll it under the tooltip.
    d.act(WHEEL_DOWN, WHEEL_DOWN & ~0x10000, *tap(DOWN_KEY), *tap(DOWN_KEY))
    d.checkpoint("tooltip-scroll", parked=False)
    d.act(key(CTRL), *tap(KEY_A), key(CTRL, False), ticks=2)
    d.checkpoint("select-all")
    # A notch, the sizer's drag with Down keys in the same push as the motion that resizes, and
    # another notch. Whether a key's scroll and the resize land in one step of CREATE's is up to the
    # timing; the kit probe lists_resize checks that case directly.
    d.push(motion(X + 500, VIEW_Y + 100), WHEEL_DOWN, WHEEL_DOWN & ~0x10000, motion(*SIZER), 0x03010001)
    d.step(1)
    d.act(motion(SIZER[0] - 200, 1), *tap(DOWN_KEY), *tap(DOWN_KEY))
    d.act(0x03000001)
    d.push(motion(X + 500, VIEW_Y + 100), WHEEL_DOWN, WHEEL_DOWN & ~0x10000)
    d.checkpoint("resize-wheel")


def build_error(d):
    """LONG does not compile: Build fills its first error's line, between lines in syntax colours, in
    the error's own pair. Select All then draws every line in the selection's pair, and a click in the
    code view clears the selection again."""
    d.wheel(WHEEL_UP, 45)
    d.menu(BUILD, 1)
    d.wait(lambda: "CC" not in d.tasks(), "the compiler to finish", ticks=80)
    d.checkpoint("build-error")
    d.act(key(CTRL), *tap(KEY_A), key(CTRL, False), ticks=2)
    d.checkpoint("select-all-error")
    x, y = cell(5, 3)
    d.click(x, y + 6)
    d.checkpoint("error-syntax")


def seed_long(image, folder):
    """LONG's GAME.C: 120 lines, every fourth a sum of one-digit numbers wider than the view. Each digit
    is a run of its own colour, a TEXT command of its own, so a whole view of them takes more than one
    16 KiB list."""
    art = struct.pack("<II", 8, 0) + bytes(8 + 8 * 1024)
    dense = "    t = " + "+".join(str(i % 10) for i in range(64)) + ";"
    lines = []
    for k in range(1, 121):
        lines.append(["int v%d = %d * 3;" % (k, k), "// line %d of the long file" % k,
                      "    if (v%d > %d) { tone(%d); }" % (k % 9, k, k), dense][k % 4])
    (folder / "GAME.C").write_text("\n".join(lines) + "\n")
    (folder / "WORLD.DAT").write_bytes(b"WLD1" + bytes(300 + 16 * 64) + art * 4 + bytes(280))
    subprocess.run(["build/aevum-disk", str(image), "mkdir", "/WORK/LONG"], check=True)
    for name in ("GAME.C", "WORLD.DAT"):
        subprocess.run(["build/aevum-disk", str(image), "put", str(folder / name), "/WORK/LONG/" + name],
                       check=True)


def boot_lists(d):
    """The "GUI lists <slot>" lines of the boot console windows, which are TERMs (TERM=ON) that draw
    with lists whatever CREATE does: waits until each TERM has sent its first list."""
    def lines():
        return {line for line in d.lines(1) if line.startswith("GUI lists ")}

    d.wait(lambda: len(lines()) >= d.tasks().count("TERM"), "the boot TERMs' first lists")
    return lines()


def run(tmp, replay, command):
    folder = Path(tmp) / command.replace(" ", "_")
    folder.mkdir()
    image = folder / "in.img"
    shutil.copyfile(create.IMAGE, image)
    if replay is not same_screen:
        seed_long(image, folder)
    if replay is art_screen:
        create.fixtures(folder, image)
    with slot(), Machine("build/aevum-mcp", "build/kernel.c32n", image, "--graphics", "v2") as m:
        d = Replay(m)
        d.step(8)
        boot = boot_lists(d)
        create.launch(d, command)
        park(d)
        replay(d)
        lists = any(line.startswith("GUI lists ") and line not in boot for line in d.lines(1))
        assert lists == ("-pixels" not in command), (command, d.lines(1)[-6:])
        return d.screens


def differ(name, pixels, lists):
    at = next(i for i in range(len(pixels)) if pixels[i] != lists[i])
    return "%s: first differs at (%d, %d): pixels %d, lists %d" % (name, X + at % W, Y + at // W, pixels[at],
                                                                    lists[at])


def main():
    runs = [(same_screen, "test c"), (scroll_screen, "LONG"), (art_screen, "test hc")]
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(6) as pool:
        jobs = [(pool.submit(run, tmp, replay, "create -pixels " + project), pool.submit(run, tmp, replay,
                 "create " + project)) for replay, project in runs]
        pairs = [(pixels.result(), lists.result()) for pixels, lists in jobs]
    failed = []
    count = 0
    for pixels, lists in pairs:
        assert [name for name, _ in pixels] == [name for name, _ in lists]
        for (name, a), (_, b) in zip(pixels, lists):
            count += 1
            if a != b:
                failed.append(differ(name, a, b))
    if failed:
        raise AssertionError("\n".join(failed))
    print("CREATE replay: %d screens drawn with lists equal those drawn with pixels" % count)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
