# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Draw lists (gui.v1 type 17) on the V2 desktop: the probe's window drawn by the desktop running its
FILL, TEXT, COPY and KEYED lists, and a list of text for the tile program, must equal the same image
run by the probe and presented. It runs twice: in the MAIN frame, whose windows take the software
path, and in the DESKTOP frame, whose windows take the GPU path (draw_gpu.HC)."""

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))

from create_screen import Desk  # noqa: E402
from lisp_demos import Machine  # noqa: E402

# The probe's 160 x 64 window: in the MAIN frame it opens in the tile right of the shell on console 3,
# under its title; on DESKTOP, from the shell on console 4, at its first free place.
MAIN = ("build/gui-v2.img", 3, (512, 32, 160, 64))
DESKTOP = ("build/compat/default.img", 4, (256, 160, 160, 64))
FILL = (2, 2, 20, 10)


def lines(machine, number):
    return [s for s in machine.tool("console_cells", id=number)["lines"] if s]


def wait(machine, shell, text):
    for _ in range(40):
        machine.step(10_000_000)
        if any(line.startswith(text) for line in lines(machine, shell)):
            return next(line for line in lines(machine, shell) if line.startswith(text))
    raise RuntimeError((text, lines(machine, 1)[-4:], lines(machine, shell)[-4:]))


def run(machine, shell, window):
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
    machine.tool("console_send", id=shell, text="q")
    machine.step(20_000_000)
    if lines(machine, shell)[-2:] != ["exit 0", "/>"]:
        raise RuntimeError(lines(machine, shell)[-4:])


with tempfile.TemporaryDirectory() as directory:
    for source, shell, window in (MAIN, DESKTOP):
        image = str(Path(directory) / "gui.img")
        shutil.copyfile(source, image)
        subprocess.run(["build/cons32-disk", image, "put", "build/draw-probe", "/WORK/DRAW"], check=True)
        with Machine("build/cons32-mcp", "build/kernel.c32n", image, "--graphics", "v2", "--disk-volatile") as m:
            run(m, shell, window)
    print("LIBGUI draw lists on V2 passed, in MAIN and on DESKTOP")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
