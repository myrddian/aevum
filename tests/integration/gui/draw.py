# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Draw lists (gui.v1 type 17) on the V2 desktop: the probe's window drawn by the desktop running its
FILL, TEXT, COPY and KEYED lists, and a list of text for the tile program, must equal the same image
run by the probe and presented. It runs twice: in the MAIN frame, whose windows take the software
path, and in the DESKTOP frame, whose windows take the GPU path (draw_gpu.HC).

Then a step held open by the continues flag must not show until its last list, though on DESKTOP the
desktop shows it once its hold runs out, and a list just before the window closes must not cost the
desktop a lost frame, which would log an error and expose every window that draws lists.

Last, "AAAA" white on black in a smooth style and in a classic one. Classic text holds only fg and
bg. Smooth text in MAIN (software) is fg where the glyph's coverage is 8 or more and bg elsewhere; on
DESKTOP (the GPU) its 15 shades fall on 5 levels, bg, three of the desktop's pool entries 16 to 30,
and fg, each pool entry's colour between bg's and fg's. Then six smooth pairs at once, one more than
the pool holds: the first five take pool entries, the sixth is drawn thresholded, and a seventh in a
later list finds every pair still shown by the window, so it is drawn thresholded and the shades the
window shows keep their colours. On DESKTOP a switch to theme WORK then rewrites the pool's colours."""

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))

from create_screen import DOWN, UP, Desk, motion  # noqa: E402
from lisp_demos import Machine  # noqa: E402

# The probe's 160 x 64 window: in the MAIN frame it opens in the tile right of the shell on console 3,
# under its title; on DESKTOP, from the shell on console 4, at its first free place.
MAIN = ("build/gui-v2.img", 3, (512, 32, 160, 64), False)
DESKTOP = ("build/compat/default.img", 4, (256, 160, 160, 64), True)
FILL = (2, 2, 20, 10)
GUI_CELL_H = 16
MOVE = 64
# The probe's "AAAA" in a smooth style and in a classic one, each 32 x 16, white (15) on black (0).
SMOOTH = (8, 40)
CLASSIC = (88, 40)
FG, BG = 15, 0
F10 = 0x01010043


def lines(machine, number):
    return [s for s in machine.tool("console_cells", id=number)["lines"] if s]


def wait(machine, shell, text):
    for _ in range(40):
        machine.step(10_000_000)
        if any(line.startswith(text) for line in lines(machine, shell)):
            return next(line for line in lines(machine, shell) if line.startswith(text))
    raise RuntimeError((text, lines(machine, 1)[-4:], lines(machine, shell)[-4:]))


def soon(machine, shell, text):
    """As wait, in steps short enough to look before the desktop's hold on an open step runs out."""
    for _ in range(400):
        machine.step(200_000)
        if any(line.startswith(text) for line in lines(machine, shell)):
            return next(line for line in lines(machine, shell) if line.startswith(text))
    raise RuntimeError((text, lines(machine, 1)[-4:], lines(machine, shell)[-4:]))


def colours(desk, window):
    x, y, w, h = FILL
    return {c for row in desk.region(*window)[y:y + h] for c in row[x:x + w]}


def move(machine, desk, window):
    """Drags the window by its title 64 pixels right and down, in steps well inside the desktop's hold
    on an open step, so that the desktop composes it again at once. Returns where it is now."""
    x, y, w, h = window
    grab = (x + w // 2, y - GUI_CELL_H // 2)
    desk.push(motion(*grab), DOWN)
    machine.step(200_000)
    desk.push(motion(grab[0] + MOVE, grab[1] + MOVE))
    machine.step(200_000)
    desk.push(UP)
    machine.step(2_000_000)
    return (x + MOVE, y + MOVE, w, h)


def slow(machine, desk, shell, window):
    """A step whose lists come every 100 ms for 2 s, each in a new colour. Once its hold has run out
    the desktop must not be held again for the same step: from 0.5 s in, each list shows as it
    comes, so no colour stays on screen for 200 ms (3.2M cycles), as it would behind another hold."""
    machine.tool("console_send", id=shell, text="n")
    machine.step(8_000_000)
    shown, since, longest = None, 0, 0
    for n in range(40):
        machine.step(400_000)
        now = colours(desk, window)
        if now != shown:
            shown, since = now, n
        longest = max(longest, (n - since + 1) * 400_000)
    if longest >= 3_200_000:
        raise RuntimeError(("the desktop was held again by the same step", longest, shown))
    done = wait(machine, shell, "DRAW SLOW")
    machine.step(20_000_000)
    if done != "DRAW SLOW 0" or colours(desk, window) != {60}:
        raise RuntimeError(("the slow step's last list", done, colours(desk, window)))


def held(machine, desk, shell, window, gpu):
    """The step held open, the step's last list, then a list just before the window closes. On
    DESKTOP the window is moved while the step is open, which composes it from its texture."""
    machine.tool("console_send", id=shell, text="n")
    opened = soon(machine, shell, "DRAW OPEN")
    moved = move(machine, desk, window) if gpu else window
    shown = colours(desk, window) | colours(desk, moved)
    if opened != "DRAW OPEN 0 0" or 31 in shown:
        raise RuntimeError(("an open step was shown", opened, shown))
    machine.step(16_000_000)
    if gpu and colours(desk, moved) != {31}:
        raise RuntimeError(("a step left open was not shown after the hold", colours(desk, moved)))
    machine.tool("console_send", id=shell, text="n")
    shut = wait(machine, shell, "DRAW SHUT")
    machine.step(20_000_000)
    if shut != "DRAW SHUT 0" or colours(desk, moved) != {32}:
        raise RuntimeError(("the step's last list", shut, colours(desk, moved)))
    if gpu:
        slow(machine, desk, shell, moved)
    else:
        machine.tool("console_send", id=shell, text="n")
        wait(machine, shell, "DRAW SLOW 0")
    machine.tool("console_send", id=shell, text="n")
    closed = wait(machine, shell, "DRAW CLOSED")
    machine.step(20_000_000)
    errors = [line for line in lines(machine, 1) if line.startswith("GUI") and "error" in line]
    if closed != "DRAW CLOSED 0 0 0 -6" or errors:
        raise RuntimeError(("a list then a close", closed, errors))
    return moved


def shades():
    """The shade, 1 to 15, of each pixel of "A" in the smooth font: 1 + coverage * 14 / 15."""
    glyph = Path("build/font8x16_smooth.bin").read_bytes()[64 * ord("A"):][:64]
    return [[1 + ((glyph[4 * r + x // 2] >> 4 * (x & 1)) & 15) * 14 // 15 for x in range(8)] for r in range(16)]


def classic_unchanged(desk, window):
    x, y, _, _ = window
    drawn = desk.region(x + CLASSIC[0], y + CLASSIC[1], 32, 16)
    if {c for row in drawn for c in row} != {FG, BG}:
        raise RuntimeError(("classic text holds more than fg and bg", [r.hex() for r in drawn]))


def levels():
    """The level, 0 (paper) to 4 (ink), of each pixel of "A" in the smooth font."""
    return [[((n - 1) * 4 + 7) // 14 for n in row] for row in shades()]


def pixels(desk, window, at, w):
    x, y, _, _ = window
    return desk.region(x + at[0], y + at[1], w, 16)


def thresholded(drawn, fg, bg):
    shade = shades()
    return all(drawn[r][i] == (fg if shade[r][i % 8] >= 8 else bg) for r in range(16) for i in range(len(drawn[0])))


def pooled(drawn, fg, bg):
    """The pool entries the run's levels 1 to 3 show, or None unless each level shows one index:
    bg, three consecutive pool entries and fg."""
    level = levels()
    seen = {}
    for r in range(16):
        for i in range(len(drawn[0])):
            seen.setdefault(level[r][i % 8], set()).add(drawn[r][i])
    if any(len(found) != 1 for found in seen.values()) or seen[0] != {bg} or seen[4] != {fg}:
        return None
    pool = [next(iter(seen[n])) for n in (1, 2, 3)]
    first = pool[0]
    return pool if pool == [first, first + 1, first + 2] and 16 <= first and first + 2 <= 30 else None


def smooth_shades(machine, desk, window, gpu):
    drawn = pixels(desk, window, SMOOTH, 32)
    if not gpu:
        if not thresholded(drawn, FG, BG):
            raise RuntimeError(("software smooth text is not thresholded at 8", [r.hex() for r in drawn]))
        return
    pool = pooled(drawn, FG, BG)
    if pool is None:
        raise RuntimeError(("smooth text is not bg, three pool shades and fg", [r.hex() for r in drawn]))
    x, y, _, _ = window
    rgb = machine.tool("frame_read", x=x + SMOOTH[0], y=y + SMOOTH[1], w=32, h=16)["rows"]
    colour = {}
    for r in range(16):
        for i in range(32):
            colour[drawn[r][i]] = bytes.fromhex(rgb[r][6 * i:6 * i + 6])
    for entry in pool:
        if not all(min(a, b) <= c <= max(a, b) for a, b, c in zip(colour[BG], colour[FG], colour[entry])):
            raise RuntimeError(("a pool shade is not between bg and fg", entry, colour))


def smooth_pool_full(machine, desk, shell, window, gpu):
    """Six pairs, the first already in the pool for this window: five in the pool, the sixth not."""
    machine.tool("console_send", id=shell, text="n")
    done = wait(machine, shell, "DRAW POOL")
    machine.step(20_000_000)
    if done != "DRAW POOL 0":
        raise RuntimeError(("the pool list", done))
    runs = [pixels(desk, window, (8 + 16 * i, 20), 16) for i in range(6)]
    if not gpu:
        if not all(thresholded(run, FG, i) for i, run in enumerate(runs)):
            raise RuntimeError(("software smooth text is not thresholded", [[r.hex() for r in run] for run in runs]))
        return
    pools = [pooled(run, FG, i) for i, run in enumerate(runs[:5])]
    if None in pools or len({p[0] for p in pools}) != 5 or not thresholded(runs[5], FG, 5):
        raise RuntimeError(("five pairs in the pool and the sixth thresholded", pools, [r.hex() for r in runs[5]]))


def smooth_pairs_pinned(machine, desk, shell, window, gpu):
    """A seventh pair while the window shows five: it is drawn thresholded, and no shade the window
    shows changes, in index or colour."""
    x, y, _, _ = window
    before = pixels(desk, window, (8, 20), 96), machine.tool("frame_read", x=x + 8, y=y + 20, w=64, h=16)
    machine.tool("console_send", id=shell, text="n")
    done = wait(machine, shell, "DRAW PINNED")
    machine.step(20_000_000)
    after = pixels(desk, window, (8, 20), 96), machine.tool("frame_read", x=x + 8, y=y + 20, w=64, h=16)
    seventh = pixels(desk, window, (8 + 16 * 6, 20), 16)
    if done != "DRAW PINNED 0" or not thresholded(seventh, FG, 6) or after != before:
        raise RuntimeError(("a pair the window shows was taken", done, [r.hex() for r in seventh]))


def smooth_theme(machine, desk, window):
    """A theme switch rewrites the pool: under WORK, 15 white and 1 black, pair (15, 1)'s shades are
    the greys a quarter, half and three quarters of the way."""
    pool = pooled(pixels(desk, window, (8 + 16, 20), 16), FG, 1)
    machine.tool("console_send", id=1, events=[F10] + [0x07000000 | ord(c) for c in "theme WORK\n"])
    for _ in range(40):
        machine.step(10_000_000)
        if any(line.startswith("GUI theme WORK") for line in lines(machine, 1)):
            break
    machine.step(20_000_000)
    drawn = pixels(desk, window, (8 + 16, 20), 16)
    x, y, _, _ = window
    rgb = machine.tool("frame_read", x=x + 8 + 16, y=y + 20, w=16, h=16)["rows"]
    colour = {drawn[r][i]: rgb[r][6 * i:6 * i + 6] for r in range(16) for i in range(16)}
    if [colour.get(entry) for entry in pool] != ["3f3f3f", "7f7f7f", "bfbfbf"]:
        raise RuntimeError(("the theme did not rewrite the pool", pool, colour))


def fonts(machine, desk, shell, window, gpu):
    machine.tool("console_send", id=shell, text="n")
    done = wait(machine, shell, "DRAW FONTS")
    machine.step(20_000_000)
    if done != "DRAW FONTS 0":
        raise RuntimeError(("the fonts list", done))
    classic_unchanged(desk, window)
    smooth_shades(machine, desk, window, gpu)
    smooth_pool_full(machine, desk, shell, window, gpu)
    smooth_pairs_pinned(machine, desk, shell, window, gpu)
    if gpu:
        smooth_theme(machine, desk, window)


def run(machine, shell, window, gpu):
    desk = Desk(machine)
    for _ in range(3):
        machine.step(50_000_000)
    machine.tool("console_send", id=shell, text="run /WORK/DRAW\n")
    wait(machine, shell, "DRAW REF")
    machine.step(20_000_000)
    presented = desk.region(*window)
    x, y, w, h = FILL
    if any(row[x:x + w] != bytes([8] * w) for row in presented[y:y + h]):
        raise RuntimeError(("the presented image is not at the window", [r.hex() for r in presented]))
    machine.tool("console_send", id=shell, text="n")
    done = wait(machine, shell, "DRAW DONE")
    machine.step(20_000_000)
    drawn = desk.region(*window)
    if done != "DRAW DONE 0 0 0 0" or drawn != presented:
        raise RuntimeError((done, [r.hex() for r in presented], [r.hex() for r in drawn]))
    moved = held(machine, desk, shell, window, gpu)
    fonts(machine, desk, shell, moved, gpu)
    machine.tool("console_send", id=shell, text="q")
    machine.step(20_000_000)
    if lines(machine, shell)[-2:] != ["exit 0", "/>"]:
        raise RuntimeError(lines(machine, shell)[-4:])


with tempfile.TemporaryDirectory() as directory:
    for source, shell, window, gpu in (MAIN, DESKTOP):
        image = str(Path(directory) / "gui.img")
        shutil.copyfile(source, image)
        subprocess.run(["build/cons32-disk", image, "put", "build/draw-probe", "/WORK/DRAW"], check=True)
        with Machine("build/cons32-mcp", "build/kernel.c32n", image, "--graphics", "v2", "--disk-volatile") as m:
            run(m, shell, window, gpu)
    print("LIBGUI draw lists on V2 passed, in MAIN and on DESKTOP")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
