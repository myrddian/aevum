# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Draw lists (gui.v1 type 17) on the V2 desktop: the probe's window drawn by the desktop running its
FILL, TEXT, COPY and KEYED lists must equal the same image run by the probe and presented."""

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))

from create_screen import Desk  # noqa: E402
from lisp_demos import Machine  # noqa: E402

# The probe's 64 x 48 window opens in the tile right of the shell on console 3, under its title.
WINDOW = (512, 32, 64, 48)
FILL = (2, 2, 20, 10)


def lines(machine, number):
    return [s for s in machine.tool("console_cells", id=number)["lines"] if s]


def wait(machine, text):
    for _ in range(40):
        machine.step(10_000_000)
        if any(line.startswith(text) for line in lines(machine, 3)):
            return next(line for line in lines(machine, 3) if line.startswith(text))
    raise RuntimeError((text, lines(machine, 1)[-4:], lines(machine, 3)[-4:]))


def run(machine):
    desk = Desk(machine)
    for _ in range(3):
        machine.step(50_000_000)
    machine.tool("console_send", id=3, text="run /WORK/DRAW\n")
    wait(machine, "DRAW REF")
    machine.step(20_000_000)
    presented = desk.region(*WINDOW)
    x, y, w, h = FILL
    if any(row[x:x + w] != bytes([8] * w) for row in presented[y:y + h]):
        raise RuntimeError(("the presented image is not at the window", [r.hex() for r in presented]))
    machine.tool("console_send", id=3, text="n")
    done = wait(machine, "DRAW DONE")
    machine.step(20_000_000)
    drawn = desk.region(*WINDOW)
    if done != "DRAW DONE 0 0 0" or drawn != presented:
        raise RuntimeError((done, [r.hex() for r in presented], [r.hex() for r in drawn]))
    machine.tool("console_send", id=3, text="q")
    machine.step(20_000_000)
    if lines(machine, 3)[-2:] != ["exit 0", "/>"]:
        raise RuntimeError(lines(machine, 3)[-4:])


with tempfile.TemporaryDirectory() as directory:
    image = str(Path(directory) / "gui.img")
    shutil.copyfile("build/gui-v2.img", image)
    subprocess.run(["build/cons32-disk", image, "put", "build/draw-probe", "/WORK/DRAW"], check=True)
    with Machine("build/cons32-mcp", "build/kernel.c32n", image, "--graphics", "v2", "--disk-volatile") as m:
        run(m)
    print("LIBGUI draw lists on V2 passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
