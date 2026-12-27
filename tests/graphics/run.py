# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Test the separately linked graphics libraries on a minimum V2 machine."""

from pathlib import Path
import shutil
import subprocess
import tempfile

from lisp_demos import Machine


def color(x, y):
    if 48 <= x < 52 and y < 64:
        add = 2 + y % 2 if x < 50 and y < 54 else 1
        return ("ab2356", "775533", "009967", "765432")[x % 2 + add - 1]
    if 28 <= x < 44 and y < 16:
        return "765432" if x in (32, 39) else "009967"
    if x in (0, 7) and y < 16:
        return "ffcc00" if y < 8 else "765432"
    if 16 <= x < 24 and 29 <= y < 37 and x % 2:
        return "775533"
    return "ab2356" if x % 2 else "124578"


def check(image, width, height):
    with Machine("build/aevum-mcp", "build/kernel.c32n", str(image), "--graphics", "v2") as m:
        m.await_prompt("/>")
        m.line(f"run ppcheck {width}")
        # The v7 test image also loads the numerical workloads. Wait through
        # all three mixed submissions before reading the published pixels.
        m.await_line("graphics published")
        for line in m.console():
            if line.startswith("mixed "):
                print(width, line, flush=True)
        for x, y in [(0, 0), (width - 64, height - 64)]:
            rows = m.tool("frame_read", x=x, y=y, w=64, h=64)["rows"]
            expected = ["".join(color(i, j) for i in range(x, x + 64)) for j in range(y, y + 64)]
            if [r.lower() for r in rows] != expected:
                raise RuntimeError(f"mixed frame at {width}x{height}, tile {x},{y}: {rows[:1]}")
        state = m.tool("video_inspect")["v2"]
        if state["commit_refusals"] or state["upload_refusals"]:
            raise RuntimeError(state)
        m.key("x")
        m.await_line("exit 0", 3)


def run(directory):
    image = directory / "test.img"
    shutil.copyfile("build/ppcheck.img", image)
    disk = ["build/aevum-disk", str(image)]
    for name in ("libg2-driver", "libgfxcore", "libpp", "libdraw", "libscene2", "libtext"):
        guest = "LIBG2DRV" if name == "libg2-driver" else name.upper()
        obj = directory / "installed.o"
        subprocess.run(disk + ["get", f"/SYS/LIB/{guest}.O", str(obj)], check=True)
        if obj.read_bytes() != Path(f"build/{name}.o").read_bytes():
            raise RuntimeError(f"stale {name} in system image")
    with Machine("build/aevum-mcp", "build/kernel.c32n", str(image), "--graphics", "v2") as m:
        m.await_prompt("/>")
        m.line("run ppcheck compute")
        m.await_prompt("/>")
        assert m.console()[-2:] == ["exit 0", "/>"], m.console()
        print("Compact PP guest jobs, REMAP, bounded loops and readback passed")
        m.line("run ppcheck io")
        m.await_prompt("/>")
        rows = m.console()
        if rows[-3:] != ["IO async DMA and reuse passed", "exit 0", "/>"]:
            raise RuntimeError(rows)
        print("Compact PP async, DMA and descriptor reuse passed")
        m.line("run ppcheck downloads")
        m.await_line("Downloads verified", 150)
        m.await_prompt("/>")
        rows = m.console()
        if rows[-2:] != ["exit 0", "/>"]:
            raise RuntimeError(rows)
        for row in rows:
            if " ticks" in row:
                print(row, flush=True)
        for demo, expected in (("numbers", "Numerical inputs and packed operations verified"),
                               ("fields", "Fields published")):
            m.line("run ppcheck " + demo)
            m.await_prompt("/>")
            rows = m.console()
            if rows[-3:] != [expected, "exit 0", "/>"]:
                raise RuntimeError(rows)
            for row in rows:
                if "checked PP" in row or "VTAB setup" in row or row == expected:
                    print(row, flush=True)
    check(image, 640, 480)
    check(image, 1024, 768)
    # The test raises LOST with a register that a protected program may not write.
    with Machine("build/aevum-mcp", "build/kernel-supervisor.c32n", str(image), "--graphics", "v2") as m:
        m.await_prompt("/>")
        m.line("run ppcheck epoch")
        m.await_line("exit 0")
    with Machine("build/aevum-mcp", "build/kernel.c32n", str(image), "--graphics", "v2") as m:
        m.await_prompt("/>")
        m.line("run ppcheck refusal")
        m.await_line("exit 0", 6)
        if m.tool("video_inspect")["v2"]["commit_refusals"] != 1:
            raise RuntimeError("expected a single refused patch commit")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp))

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
