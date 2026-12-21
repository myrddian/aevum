# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Launch the bundled demos in turn from one ordinary V2 desktop session."""

from lisp_demos import Machine


def lines(machine, console):
    return [line for line in machine.tool("console_cells", id=console)["lines"] if line]


def command(machine, text):
    for char in text + "\n":
        machine.tool("input_push", word=0x07000000 | ord(char))


def desktop(machine):
    assert machine.tool("video_inspect")["width"] == 1024, lines(machine, 1)
    # A stale 640-wide page can be scanned out at 1024 after graphics close.
    for x, y, expected in ((0, 0, "ff004d"), (23, 170, "422969"), (0, 552, "12152e")):
        pixel = machine.tool("frame_read", x=x, y=y, w=1, h=1)["rows"][0]
        assert pixel == expected, (x, y, pixel, lines(machine, 1))
    title = machine.tool("glyph_read", x=18, y=6, w=20, h=1)["lines"][0]
    assert title.strip().startswith("SHELL"), title


def star_seeker(machine):
    command(machine, "run maze")
    for _ in range(5):
        machine.step(25_000_000)
        if "Native Lisp demos" in lines(machine, 4):
            break
    assert "Native Lisp demos" in lines(machine, 4), lines(machine, 4)
    machine.tool("input_push", word=0x07000033)
    for _ in range(25):
        machine.step(40_000_000)
        row = machine.tool("frame_read", x=80, y=120, w=64, h=1)["rows"][0]
        if "ffa2bd" in row:
            break
    else:
        raise AssertionError(("Star Seeker robot missing", lines(machine, 4)))
    machine.tool("input_push", word=0x07000020)
    machine.step(32_000_000)
    machine.tool("input_push", word=0x07000071)
    for _ in range(12):
        machine.step(15_000_000)
        if lines(machine, 4)[-1:] == ["LISP>"]:
            break
    desktop(machine)
    assert lines(machine, 4)[-1:] == ["LISP>"], lines(machine, 4)
    command(machine, "(+ 20 22)")
    machine.step(25_000_000)
    assert lines(machine, 4)[-2:] == ["42", "LISP>"], lines(machine, 4)
    command(machine, "(mz3-cute)")
    machine.step(45_000_000)
    assert machine.tool("video_inspect")["width"] == 640, lines(machine, 4)
    machine.tool("input_push", word=0x0700001B)
    machine.step(45_000_000)
    desktop(machine)
    assert lines(machine, 4)[-1:] == ["LISP>"], lines(machine, 4)
    command(machine, ":quit")
    machine.step(30_000_000)
    assert lines(machine, 4)[-2:] == ["exit 0", "/>"], lines(machine, 4)
    print("Star Seeker returned to a live desktop listener and shell")


def rotation(machine):
    # Transfers alone can increase frame_published. Count visible flips over
    # a complete 256-step rotation instead, sampling once per video refresh.
    before = machine.tool("video_inspect")
    last = before["v2"]["raster_front"]
    for i in range(256):
        machine.step(266_667 if i % 3 != 2 else 266_666)
        video = machine.tool("video_inspect")
        assert video["v2"]["raster_front"] != last, (i, video)
        last = video["v2"]["raster_front"]
    assert video["frame"] - before["frame"] == 256
    print("COPBLIT filled mesh: 256 flips in 256 refreshes")


def show(machine, name):
    command(machine, "run " + name)
    for _ in range(12):
        machine.step(18_000_000)
        video = machine.tool("video_inspect")
        if video["width"] == 640:
            break
    assert video["width"] == 640, (name, lines(machine, 4))
    # The mode switch precedes asset and audio uploads. Wait for actual animation.
    first = video["v2"]["frame_published"]
    for _ in range(24):
        machine.step(10_000_000)
        video = machine.tool("video_inspect")
        if video["v2"]["frame_published"] >= first + 3:
            break
    assert video["width"] == 640 and video["v2"]["frame_published"] >= first + 3, name
    if name in ("copblit", "copblit2"):
        for x, y, colour in ((0, 0, "16102e"), (23, 27, "bbaddd"), (0, 152, "fdc799")):
            pixel = machine.tool("frame_read", x=x, y=y, w=1, h=1)["rows"][0]
            assert pixel == colour, (name, x, y, pixel)
    if name == "copblit":
        rotation(machine)
    if name in ("tunnel", "flux2"):
        # Both use the same binary. Only the polar tunnel has a 64-line index-zero border.
        for y in (16, 432):
            row = machine.tool("frame_read", layer="raster", x=100, y=y, w=64, h=1)["rows"][0]
            assert (row == "00" * 64) == (name == "tunnel"), (name, row)
        center = machine.tool("frame_read", layer="raster", x=100, y=210, w=64, h=1)["rows"][0]
        assert (max(bytes.fromhex(center)) > 15) == (name == "tunnel"), name
    machine.tool("input_push", word=0x07000071)
    # Wait for the first restored desktop publication after the
    # application relinquishes graphics. The raster mode switches first.
    for _ in range(10):
        machine.step(10_000_000)
        if lines(machine, 4)[-2:] == ["exit 0", "/>"]:
            if machine.tool("frame_read", x=23, y=170, w=1, h=1)["rows"] == ["422969"]:
                break
    desktop(machine)
    assert lines(machine, 4)[-2:] == ["exit 0", "/>"], (name, lines(machine, 4))
    print("V2 desktop demo:", name, "presented and returned to the shell")


def main():
    with Machine("build/cons32-mcp", "build/kernel.c32n", "build/default.img",
                 "--graphics", "emulator_2", "--disk-volatile") as m:
        for _ in range(3):
            m.step(50_000_000)
        command(m, "help demos")
        m.step(20_000_000)
        guide = lines(m, 4)
        for demo in ("liquid", "flux2", "tunnel", "duel", "afterglow", "copblit", "copblit2"):
            assert any(line.startswith("run " + demo + " ") for line in guide), guide
            show(m, demo)
        star_seeker(m)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
