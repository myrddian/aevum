# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""The tallest resizable windows on the compact V2 DESKTOP, which keeps its taskbar on the screen's last
row, with the LIBGUI probe (client.c). A window opened with 1024 x 736 images, GUI_KIT_H_MAX, gets a
body of 1024 x 720 above the taskbar and is told so at once. One whose least body is 736 too is told
nothing, and the sizing control cannot take it over the taskbar."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from compact_bench import DOWN, IMAGE, UP, guest, motion, pixels, send, settle  # noqa: E402

BUILD = Path("build")
SHELL = 4
TASK_ROW = 47
# The window opens at (0, 16), 1024 x 736 with its title; its sizing control is 84 pixels from the right.
SIZER = (1024 - 84, 24)


def lines(m):
    return [line for line in m.tool("console_cells", id=SHELL)["lines"] if line]


def task_row(m):
    return b"".join(pixels(m, x, 16 * TASK_ROW, 64, 16) for x in range(0, 1024, 64))


def start(m, mode):
    settle(m, 8)
    for _ in range(20):
        if lines(m)[-1:] == ["/>"]:  # a command typed before the shell's prompt is lost
            break
        settle(m, 1)
    m.tool("console_send", id=SHELL, text="/BIN/TST/GUIPROBE %s\n" % mode)
    for _ in range(60):
        settle(m, 1)
        if "KIT READY" in lines(m):
            break
    assert "KIT READY" in lines(m), lines(m)
    send(m, motion(900, 600))
    settle(m, 2)


def drag(m, end):
    send(m, motion(*SIZER), DOWN)
    settle(m, 1)
    send(m, motion(*end))
    settle(m, 1)
    send(m, UP, motion(900, 600))
    settle(m, 2)


def resizes(m):
    return [line for line in lines(m) if line.startswith("RESIZE")]


def tall(disk):
    with guest(BUILD, disk) as m:
        start(m, "kittall")
        assert resizes(m) == ["RESIZE 1024 720 0"], lines(m)
        assert not {8, 12} & set(task_row(m)), "the window covers the taskbar"


def least(disk):
    with guest(BUILD, disk) as m:
        start(m, "kitleast")
        assert resizes(m) == [], lines(m)
        bar = task_row(m)
        assert not {8, 12} & set(bar), "the window covers the taskbar"
        # Up to the bar would ask for less than the least body, and down to the foot for more than the
        # desktop's tallest window.
        for end in ((SIZER[0], 4), (SIZER[0], 767)):
            drag(m, end)
            assert task_row(m) == bar, ("the sizing control took the window over the taskbar", end)
        assert resizes(m) == [], lines(m)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "kit_tall.img"
        shutil.copyfile(IMAGE, disk)
        subprocess.run([BUILD / "aevum-disk", disk, "put", BUILD / "gui-probe", "/BIN/TST/GUIPROBE"], check=True)
        tall(disk)
        least(disk)
    print("V2 desktop told a 1024 x 736 window its 1024 x 720 body above the taskbar, and kept a window"
          " with a 736 least body off it")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
