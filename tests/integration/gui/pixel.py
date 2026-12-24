# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Check the clipboard across tasks and the pixels presented by the real editor."""

from pathlib import Path
import shutil
import subprocess
import tempfile

from create_screen import motion as to
from lisp_demos import Machine

PARK = to(200, 600)  # over the shell, so that the arrow, which V2 draws in the raster, hides no pixel read


def motion(x, y):
    return to(532 + 16 * x, 80 + 16 * y)


def run(m):
    def send(text="", events=(), steps=1):
        m.tool("console_send", id=1, events=list(events) + [0x07000000 | ord(c) for c in text])
        for _ in range(steps):
            m.step(20_000_000)

    def ctrl(scan):
        send(events=[0x010100e0, 0x01010000 | scan, 0x01000000 | scan, 0x010000e0])

    def shell():
        return [line for line in m.tool("console_cells", id=3)["lines"] if line]

    def check(x, y, colour):
        send(events=[PARK])
        for attempt in range(9):
            if attempt:
                m.step(10_000_000)
            rows = m.tool("frame_read", layer="raster", x=532 + 16*x, y=80 + 16*y, w=1, h=1)["rows"]
            if rows == [f"{colour:02x}"]:
                break
        assert rows == [f"{colour:02x}"], (x, y, rows, colour, shell()[-4:])

    for _ in range(3):
        m.step(50_000_000)
    send("run /WORK/CLIP\n", steps=3)
    assert "exit 0" in shell(), shell()
    send("pixel /WORK/A.PX\n", steps=2)
    check(3, 2, 0)
    # A burst longer than the mailbox, followed by a release outside the pane.
    down, up = 0x03010001, 0x03000001
    drag = [motion(2, 2), down] + [motion(x, 2) for x in range(3, 15)]
    send(events=drag + [PARK, up])
    send(events=[motion(3, 3)])
    check(3, 3, 0)
    check(3, 2, 9)
    check(14, 2, 9)
    send("m")
    send(events=[motion(2, 2), down, motion(5, 3), up])
    ctrl(27)
    check(3, 2, 0)
    check(6, 2, 9)
    send("z")
    check(3, 2, 9)
    send("y")
    check(3, 2, 0)
    send("s")
    send("q")
    # The owner has exited. The shell sees hex rows as a single unexecuted draft.
    ctrl(25)
    assert shell()[-1] == "/> 9999 0000", shell()
    send("\b" * 9)
    send("run /WORK/CLIP selection\n", steps=2)
    assert shell()[-2:] == ["exit 0", "/>"], shell()
    send("pixel /WORK/B.PX\n", steps=2)
    send(events=[motion(8, 6)])
    ctrl(25)
    check(8, 6, 9)
    check(11, 6, 9)
    check(12, 6, 0)
    check(8, 7, 0)
    send("s")
    send("q")
    send("pixel /WORK/B.PX\n", steps=2)
    check(8, 6, 9)
    send("q")
    # Publish text alone and exercise the editor's fallback parser.
    send("12")
    send(events=[0x010100e0, 0x01010006, 0x07000003, 0x01000006, 0x010000e0])
    send(events=[0x01010050, 0x01000050])
    ctrl(25)
    assert shell()[-1] == "/> 1122", shell()
    ctrl(27)
    send("ABCD")
    ctrl(27)
    assert shell()[-1] == "/>", shell()
    send("pixel /WORK/A.PX\n", steps=2)
    check(3, 2, 0)
    check(6, 2, 9)
    send(events=[motion(15, 15)])
    send("v")
    check(12, 15, 10)
    check(15, 15, 13)
    send("q")
    check(15, 15, 13)
    send("q")
    assert shell()[-1] == "/>", shell()


with tempfile.TemporaryDirectory() as directory:
    image = str(Path(directory) / "gui.img")
    shutil.copyfile("build/gui-v2.img", image)
    subprocess.run(["build/aevum-disk", image, "put", "build/clip-probe", "/WORK/CLIP"], check=True)
    saved = str(Path(directory) / "saved.img")
    sprite = Path(directory) / "b.px"
    with Machine("build/aevum-mcp", "build/kernel.c32n", image, "--graphics", "v2", "--disk-out", saved) as machine:
        run(machine)
    subprocess.run(["build/aevum-disk", saved, "get", "/WORK/B.PX", str(sprite)], check=True)
    rows = ["0" * 16] * 16
    rows[6] = "0000000099990000"
    assert sprite.read_bytes() == ("\n".join(rows) + "\n").encode("ascii")
    print("PIXEL typed clipboard, cross-task paste, editing and persistence passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
