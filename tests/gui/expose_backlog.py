# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""An expose the desktop could not post at once still reaches its window. The LIBKIT probe's expose
mode (tests/integration/gui/kit_probe_expose.c) draws a window with lists, redraws it in another
colour on the GPU, and sleeps. Meanwhile the test sends more characters than its port and backlog
hold and runs TUNNEL from the MAIN frame's shell, a loan that overwrites the window's image, so the
desktop's expose finds the queue full. The probe then wakes, changes one corner and stays. Its window
must show what it drew before the loan, but for the corner."""

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "integration" / "gui"))

from lisp_demos import Machine  # noqa: E402
from create_screen import SHELL, Desk  # noqa: E402

CORNER = 16


def screen(d):
    return d.region(0, 0, 1024, 768)


def body(before, after):
    """The window's body: the bounds of the pixels that became its fill colour, the commonest change."""
    counts = {}
    for y in range(768):
        for x in range(1024):
            if before[y][x] != after[y][x]:
                counts[after[y][x]] = counts.get(after[y][x], 0) + 1
    fill = max(counts, key=counts.get)
    xs = [x for y in range(768) for x in range(1024) if before[y][x] != after[y][x] and after[y][x] == fill]
    ys = [y for y in range(768) for x in range(1024) if before[y][x] != after[y][x] and after[y][x] == fill]
    return min(xs), min(ys), max(xs) + 1, max(ys) + 1


def printed(d, text):
    return any(text in line for line in d.lines(SHELL))


def width(d, pixels):
    for _ in range(24):
        d.m.step(25_000_000)
        if d.m.tool("video_inspect")["width"] == pixels:
            return
    raise AssertionError((pixels, d.lines(1)[-4:]))


def main():
    with tempfile.TemporaryDirectory() as tmp:
        image = Path(tmp) / "in.img"
        shutil.copyfile("build/compat/default.img", image)
        subprocess.run(["build/aevum-disk", str(image), "put", "build/kit-probe", "/WORK/KITPROBE"], check=True)
        with Machine("build/aevum-mcp", "build/kernel.c32n", image, "--graphics", "v2") as m:
            d = Desk(m)
            d.step(8)
            d.wait(lambda: d.lines(SHELL)[-1:] == ["/>"], "the shell to start")
            empty = screen(d)
            m.tool("console_send", id=SHELL, text="run /WORK/KITPROBE expose &\n")
            d.wait(lambda: printed(d, "EXPOSE READY"), "the probe's window", ticks=60)
            d.step(2)
            ready = screen(d)
            left, top, right, bottom = body(empty, ready)
            for _ in range(8):
                m.tool("console_send", id=1, events=[0x07000041] * 20)
                m.step(2_000_000)
            d.step(2)
            m.tool("console_send", id=3, text="run tunnel\n")
            width(d, 640)
            d.push(0x07000071)
            width(d, 1024)
            assert any(line.startswith("GUI returned ") for line in d.lines(1)), d.lines(1)[-4:]
            assert not printed(d, "EXPOSE DONE"), "the probe woke before the loan ended"
            d.wait(lambda: printed(d, "EXPOSE DONE"), "the probe to wake", ticks=120)
            d.step(4)
            done = screen(d)
    wrong = [(x, y) for y in range(top, bottom) for x in range(left, right)
             if (x - left >= CORNER or y - top >= CORNER) and done[y][x] != ready[y][x]]
    corner = {done[y][x] for y in range(top, top + CORNER) for x in range(left, left + CORNER)}
    assert not wrong, "%d pixels of the window differ, first at %s" % (len(wrong), wrong[0])
    assert len(corner) == 1 and corner != {ready[top][left]}, corner
    print("Expose: a window whose queue was full when it lost its image was drawn again")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
