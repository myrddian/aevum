# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Check the installed V2 libraries, rendered indices and device work."""

from pathlib import Path
import shutil
import subprocess
import tempfile

from railball import Machine, SPACE, tap


def pixels(m, x, y, w, h):
    return [bytes.fromhex(row) for row in
            m.tool("frame_read", layer="raster", x=x, y=y, w=w, h=h)["rows"]]


def art(x, y):
    return y % 250 + 1 if x == 1 else x % 7


def masked(x, y):
    if 7 <= y < 80:
        if x < 71:
            return art(x + 5, y - 6) or 42
        if 81 <= x < 155:
            return art(x - 79, y - 6) or 21
    return 21


def profile(m):
    return m.tool("gfx_profile", action="read", back=0, count=1)["profile"]["total"]


def copies(m, listed):
    m.line("run copytest g2" if listed else "run copytest")
    m.tool("gfx_profile", action="start")
    m.step(40_000_000)
    assert not m.tool("gfx_profile", action="read", count=1).get("warning")
    total = profile(m)
    assert total["pixels"] == 640 * 384, total
    assert total["vram"] == 2 * 640 * 384, total
    for y in (0, 50, 255, 383):
        for x in (0, 576):
            assert pixels(m, x, y, 64, 1)[0] == bytes(art(x + i, y) for i in range(64))

    # Sample both sides of the clip and the transparent runs. Repeating
    # the list also exercises the driver's incremental writes.
    for _ in range(2 if listed else 1):
        tap(m, SPACE)
        m.step(10_000_000)
        assert profile(m)["pixels"] == 71 * 73
        for x in (0, 64, 128):
            for y in (6, 17):
                expected = [bytes(masked(i, j) for i in range(x, x + 64)) for j in range(y, y + 64)]
                assert pixels(m, x, y, 64, 64) == expected, (x, y)

    # XOR before the view budget is used, eight PP copies and a ninth fallback.
    tap(m, SPACE)
    m.step(10_000_000)
    page = m.tool("gfx_profile", action="read", count=1)
    assert not page.get("warning"), page.get("warning")
    # Each row fits in a source sector. Only XOR also reads the destination.
    costs = []
    for first in range(0, page["profile"]["commands"], 16):
        events = m.tool("gfx_profile", action="read", first=first, count=16)["profile"]["events"]
        costs.extend(e["work"]["vram"] for e in events if e["op"] == "COPY")
    assert costs == [2 * 64 * 128 + 4096, 64 * 128 + 4096], costs
    assert page["profile"]["total"]["pixels"] == 8 * 64 * 64
    for tile in range(10):
        xor = 21 if tile == 0 else 0
        expected = [bytes(art(i, j) ^ xor for i in range(64)) for j in range(64)]
        assert pixels(m, tile * 64, 0, 64, 64) == expected, tile
    tap(m, SPACE)
    m.step(10_000_000)
    assert m.console()[-3:] == ["copy 0", "exit 0", "/>"], m.console()


def run(disk, *options):
    return Machine("build/cons32-mcp", "build/kernel.c32n", disk, "--disk-volatile", *options)


def verify(folder):
    disk = folder / "test.img"
    shutil.copyfile("build/shell.img", disk)
    for name, guest in [("libgfx", "LIBGFX"), ("libg2", "LIBG2"), ("libg2-debug", "LIBG2D"),
                        ("libg2-driver", "LIBG2DRV")]:
        obj = folder / name
        subprocess.run(["build/cons32-disk", disk, "get", "/SYS/LIB/" + guest + ".O", obj], check=True)
        assert obj.read_bytes() == Path("build/" + name + ".o").read_bytes(), guest
    subprocess.run(["build/cons32-disk", disk, "put", "build/v2-copy", "/BIN/COPYTEST"], check=True)
    for legacy in ("emulator_1", "emulator_2"):
        with run(disk, "--graphics", legacy) as m:
            m.await_prompt("/>")
            m.line("run copytest reject")
            m.step(40_000_000)
            assert m.console()[-3:] == ["V2 required", "exit 0", "/>"], m.console()
    with run(disk) as m:
        m.await_prompt("/>")
        copies(m, False)
        copies(m, True)
        m.line("run copytest wide")
        m.tool("gfx_profile", action="start")
        m.step(40_000_000)
        assert profile(m)["pixels"] == (64 + 65) * 64, profile(m)
        for x, y, start in [(960, 704, 0), (769, 513, 1), (770, 513, 2)]:
            expected = [bytes(art(i + start, j) for i in range(64)) for j in range(64)]
            assert pixels(m, x, y, 64, 64) == expected, (x, y)
        tap(m, SPACE)
        m.step(10_000_000)
        assert m.console()[-2:] == ["exit 0", "/>"], m.console()
        m.line("run copytest direct")
        m.tool("gfx_profile", action="start")
        m.step(40_000_000)
        assert profile(m)["vram"] == 640 * 480
        assert pixels(m, 639, 479, 1, 1) == [bytes([88])]
        tap(m, SPACE)
        m.step(10_000_000)
        assert m.console()[-2:] == ["exit 0", "/>"], m.console()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as scratch:
        verify(Path(scratch))
    print("V2 SDK, copy traffic, clipping, masking, view limits and direct clear passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
