# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Make a sprite through the UI, inspect its tile bytes, and play it on the buffered raster."""

from pathlib import Path
import struct
import subprocess
import tempfile

from lisp_demos import Machine


def point(x, y):
    return 0x02000000 | ((32 + y) << 10) | (512 + x)


def cell(x, y, size=16):
    zoom = 256 // size
    return point(12 + x * zoom + zoom // 2, 40 + y * zoom + zoom // 2)


def run(m):
    def send(text="", events=(), clocks=12_000_000):
        m.tool("console_send", id=1, events=list(events) + [0x07000000 | ord(c) for c in text])
        m.step(clocks)

    def click(pos, end=None):
        send(events=[pos, 0x03010001, end or pos, 0x03000001])

    def shell():
        return [line for line in m.tool("console_cells", id=3)["lines"] if line][-5:]

    def close_editor():
        send("q")
        for _ in range(6):
            if shell()[-1] == "/>":
                return
            m.step(5_000_000)
        assert shell()[-1] == "/>", shell()

    def read(x, y, layer="raster"):
        return m.tool("frame_read", x=x, y=y, w=1, h=1, layer=layer)["rows"][0]

    def check(x, y, colour, size=16):
        pos = cell(x, y, size)
        for attempt in range(9):
            if attempt:
                m.step(10_000_000)
            actual = read(pos & 1023, (pos >> 10) & 1023)
            if actual == f"{colour:02x}":
                break
        assert actual == f"{colour:02x}", (x, y, actual, colour, shell())

    for _ in range(3):
        m.step(50_000_000)
    send("pixel /WORK/HERO.SPR 16\n", clocks=45_000_000)
    send("f")
    click(cell(2, 2))
    check(15, 15, 9)
    click(point(380, 255))
    send("2l")
    click(cell(0, 0), cell(0, 15))
    check(0, 5, 2)
    check(1, 5, 9)
    click(point(150, 350))  # Duplicate frame.
    send("h+")
    check(0, 5, 9)
    check(15, 5, 2)
    send("i")
    check(15, 5, 9)
    send("z")
    check(15, 5, 2)
    send("jo")
    check(15, 5, 13)
    send("r")
    check(15, 5, 2)
    send("z")
    check(15, 5, 13)
    send("y")
    check(15, 5, 2)
    send("ost")
    close_editor()
    send("pixel /WORK/HERO.SPR\n", clocks=45_000_000)
    check(0, 5, 2)
    click(point(90, 410))
    check(15, 5, 2)
    send(" ")
    seen = set()
    for _ in range(24):
        m.step(2_000_000)
        seen.add(read(532, 160))
    assert seen == {"02", "09"}, seen
    close_editor()
    send("run sprplay /WORK/HERO.SPR\n", clocks=45_000_000)
    m.step(30_000_000)
    assert read(320, 240, "composed") == "ffa300", shell()
    m.tool("input_push", word=0x0101004f)
    m.step(14_000_000)
    m.tool("input_push", word=0x0100004f)
    assert read(320, 240, "composed") == "384464"
    strip = "".join(m.tool("frame_read", x=x, y=240, w=64, h=1)["rows"][0]
                    for x in range(320, 640, 64))
    assert "ffa300" in strip, shell()
    m.tool("input_push", word=0x07000071)
    m.step(40_000_000)
    assert shell()[-2:] == ["exit 0", "/>"], shell()

    for size in (8, 32):
        send(f"pixel /WORK/S{size}.SPR {size}\n", clocks=45_000_000)
        send("f")
        click(cell(0, 0, size))
        check(size - 1, size - 1, 9, size)
        send("e")
        click(cell(size - 1, size - 1, size))
        check(size - 1, size - 1, 0, size)
        send("st")
        close_editor()


def verify(disk, root):
    def get(name):
        path = root / name
        subprocess.run(["build/cons32-disk", disk, "get", "/WORK/" + name, str(path)], check=True)
        return path.read_bytes()

    for size in (8, 32):
        assert get(f"S{size}.SPR.TIL") == bytes([0x99]) * (size * size // 2 - 1) + b"\x09"
    project = get("HERO.SPR")
    assert struct.unpack("<4sIII2B", project[:18]) == (b"SPR1", 16, 2, 7, 3, 4)
    assert len(project) == 24 + 2 * 3 * 256
    # A column at the left edge of frame 1, then at the right edge of frame 2.
    left = bytes.fromhex("92999999") * 8
    right = bytes.fromhex("99999929") * 8
    plain = bytes([0x99]) * 32
    assert get("HERO.SPR.TIL") == (left + plain) * 2 + (plain + right) * 2


with tempfile.TemporaryDirectory() as directory:
    for graphics in ("v1", "v2"):
        image = str(Path(directory) / f"{graphics}.img")
        disk = "build/gui-v2.img" if graphics == "v2" else "build/gui-v1.img"
        with Machine("build/cons32-mcp", "build/kernel.c32n", disk,
                     "--graphics", "emulator_2" if graphics == "v2" else "emulator_1", "--disk-out", image) as machine:
            run(machine)
        verify(image, Path(directory))
        print(f"Sprite Studio {graphics} frames, layers, timing, export and game playback passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
