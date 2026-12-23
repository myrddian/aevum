# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Patches of one window that the desktop takes in one frame and that do not fit in its packed upload
(system/gui/staging.HC), with patch_probe.c. All must show, and no upload may be refused: a frame that
fails is drawn again whole, half a second later, and logged as a look error."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from compact_bench import IMAGE, desk_shell, guest, pixels, settle  # noqa: E402
from menus import TASK_ROW, char, click, park, send, task_button  # noqa: E402

BUILD = Path("build")
WIDTH, HEIGHT, PLAIN = 488, 596, 2
PATCHES = ((4, 6, 56, 26, 9), (64, 112, 84, 412, 10), (52, 570, 188, 16, 12))


def told(m, line):
    for _ in range(30):
        if line in m.tool("console_cells", id=desk_shell(m))["lines"]:
            return
        settle(m, 1)
    raise AssertionError((line, m.tool("console_cells", id=desk_shell(m))["lines"]))


def plain(m, x, y):
    return x >= 0 and y >= 0 and pixels(m, x, y, 1, 1) == bytes([PLAIN])


def body(m):
    """The top left pixel of the probe's body, found from its middle."""
    x, y = next((x, y) for y in range(300, 500, 40) for x in range(300, 800, 40)
                if all(plain(m, x + i, y + j) for i in (0, 60, 120) for j in (0, 40, 80)))
    while plain(m, x - 1, y):
        x -= 1
    while plain(m, x, y - 1):
        y -= 1
    return x, y


def check(m):
    settle(m, 10)
    m.tool("console_send", id=desk_shell(m), text="/BIN/TST/PATCHES\n")
    told(m, "PATCH READY")
    settle(m, 1)
    park(m)
    left, top = body(m)
    send(m, char("p"))
    click(m, left + WIDTH - 60, top - 8)
    park(m)
    assert not plain(m, left, top), "the window did not minimise"
    told(m, "PATCH SENT")
    click(m, task_button(m, "Patches") + 40, 16 * TASK_ROW + 8)
    park(m)
    for x, y, w, h, colour in PATCHES:
        for px, py in ((x, y), (x + w - 1, y), (x, y + h - 1), (x + w - 1, y + h - 1), (x + w // 2, y + h // 2)):
            assert pixels(m, left + px, top + py, 1, 1) == bytes([colour]), (px, py, colour)
        assert plain(m, left + x - 1, top + y) and plain(m, left + x + w, top + y + h - 1), (x, y)
    settle(m)  # and no error in the log


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "patches.img"
        shutil.copyfile(IMAGE, disk)
        subprocess.run([BUILD / "aevum-disk", disk, "put", BUILD / "patch-probe", "/BIN/TST/PATCHES"], check=True)
        with guest(BUILD, disk) as m:
            check(m)
    print("The desktop showed three patches of one frame that its packed upload cannot hold, with none refused")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
