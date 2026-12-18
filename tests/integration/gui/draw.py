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
DESKTOP (the GPU) each of the 15 shades of its coverage is one palette index, bg for the first and fg
for the last, at least one is neither, and they grow no darker from bg to fg."""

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


def smooth_shades(machine, desk, window, gpu):
    x, y, _, _ = window
    drawn = desk.region(x + SMOOTH[0], y + SMOOTH[1], 32, 16)
    shade = shades()
    seen = {}
    for r in range(16):
        for i in range(32):
            seen.setdefault(shade[r][i % 8], set()).add(drawn[r][i])
    if not gpu:
        wanted = {n: {FG if n >= 8 else BG} for n in seen}
        if seen != wanted:
            raise RuntimeError(("software smooth text is not thresholded at 8", seen))
        return
    ramp = {n: next(iter(found)) for n, found in seen.items() if len(found) == 1}
    if len(ramp) != len(seen) or ramp.get(1) != BG or ramp.get(15) != FG or set(ramp.values()) <= {FG, BG}:
        raise RuntimeError(("smooth text is not one index a shade from bg to fg", seen))
    rgb = machine.tool("frame_read", x=x + SMOOTH[0], y=y + SMOOTH[1], w=32, h=16)["rows"]
    light = {}
    for r in range(16):
        for i in range(32):
            red, green, blue = bytes.fromhex(rgb[r][6 * i:6 * i + 6])
            light[drawn[r][i]] = 2 * red + 5 * green + blue
    order = [light[ramp[n]] for n in sorted(ramp)]
    if order != sorted(order):
        raise RuntimeError(("smooth shades grow darker toward fg", ramp, order))


def fonts(machine, desk, shell, window, gpu):
    machine.tool("console_send", id=shell, text="n")
    done = wait(machine, shell, "DRAW FONTS")
    machine.step(20_000_000)
    if done != "DRAW FONTS 0":
        raise RuntimeError(("the fonts list", done))
    classic_unchanged(desk, window)
    smooth_shades(machine, desk, window, gpu)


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
