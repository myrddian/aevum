# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Check CPU-only linkage and all four V2 REMAP slots on a private shell disk."""

from math import atan2, hypot, sin, tan, tau
from pathlib import Path
import shutil
import subprocess
import tempfile

from railball import Machine, SPACE, tap


def expected():
    sine = bytes(128 + round(127 * sin(tau * i / 256)) for i in range(256))
    tangent = bytearray(256)
    for i in range(128):
        if i != 64:
            value = 32768 + round(512 * tan(tau * i / 256))
            tangent[i], tangent[i + 128] = value % 256, value // 256
    angle, length, product = [bytearray(256) for _ in range(3)]
    for x in range(-8, 8):
        for y in range(-8, 8):
            i = 16 * (x % 16) + y % 16
            angle[i] = round(256 * atan2(y, x) / tau) % 256
            length[i] = round(16 * hypot(x, y))
            product[i] = x * y + 56
    gamma = bytes(round(255 * (x / 255) ** (1 / 2.2)) for x in range(256))
    inverse = bytes(255 - x for x in sine)
    smooth = bytes(round(x * x * (765 - 2 * x) / 65025) for x in sine)
    return [sine, tangent, angle, length, product, gamma, inverse, smooth]


def install(folder):
    disk = folder / "math.img"
    shutil.copyfile("build/shell.img", disk)
    for name, path in [("LIB/LIBMATH.O", "build/libmath.o"),
                       ("INCLUDE/cons32_math.h", "compiler/runtime/include/cons32_math.h"),
                       ("INCLUDE/cons32_math_pp.h", "compiler/runtime/include/cons32_math_pp.h")]:
        dest = folder / Path(path).name
        subprocess.run(["build/cons32-disk", disk, "get", "/SYS/" + name, dest], check=True)
        assert dest.read_bytes() == Path(path).read_bytes(), name
    for program in ("cpu", "pp"):
        subprocess.run(["build/cons32-disk", disk, "put", "build/math-" + program,
                        "/BIN/MATH" + program.upper()], check=True)
    return disk


def lighting(m):
    def sample():
        return m.tool("frame_read", layer="raster", x=288, y=16, w=64, h=64)["rows"]

    m.line("run lutlight")
    m.step(30_000_000)
    first = sample()
    assert m.tool("video_inspect")["width"] == 640, m.console()
    m.key(" ")
    m.step(8_000_000)
    paused = sample()
    assert paused != first
    m.step(8_000_000)
    assert sample() == paused
    m.key(" ")
    m.step(20_000_000)
    assert sample() != paused
    m.key("q")
    m.step(10_000_000)
    assert m.console()[-2:] == ["exit 0", "/>"], m.console()


def verify(disk):
    with Machine("build/cons32-mcp", "build/kernel.c32n", str(disk),
                 "--graphics", "v2", "--disk-volatile") as m:
        m.await_prompt("/>")
        m.line("run mathcpu")
        m.step(20_000_000)
        assert m.console()[-3:] == ["LIBMATH CPU 0", "exit 0", "/>"], m.console()
        m.line("run mathpp")
        m.step(20_000_000)
        rows = expected()
        for x in range(0, 512, 64):
            pixels = m.tool("frame_read", layer="raster", x=x, y=0, w=64, h=8)["rows"]
            assert len(pixels) == len(rows)
            for y, row in enumerate(pixels):
                assert bytes.fromhex(row) == (rows[y] * 2)[x:x+64], (x, y, row, m.console())
        tap(m, SPACE)
        m.step(10_000_000)
        assert m.console()[-3:] == ["LIBMATH PP 0", "exit 0", "/>"], m.console()
        lighting(m)


with tempfile.TemporaryDirectory() as tmp:
    verify(install(Path(tmp)))
print("LIBMATH CPU, installed SDK, T0-T3 and 4096 V2 raster bytes passed. LUTLIGHT moved, paused, resumed and exited.")
