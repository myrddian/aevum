# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Exercise compact LOGO and RAILBALL through the real shell and raster."""

from pathlib import Path
import sys

from gui.logo import Logo, key
from lisp_demos import Machine
from railball import ENTER, ESCAPE, HELMET, color_x, tap


def pixels(machine, x, y, width, height):
    rows = machine.tool("frame_read", layer="raster", x=x, y=y, w=width, h=height)["rows"]
    return b"".join(bytes.fromhex(row) for row in rows)


def glyph(font, ch, ink, paper):
    start = ord(ch) * 16
    return bytes(ink if row & (128 >> bit) else paper
                 for row in font[start:start + 16] for bit in range(8))


def logo(machine, font):
    machine.await_prompt("/>")
    machine.line("cd bin")
    machine.step(3_000_000)
    app = Logo(machine, "shell")
    assert pixels(machine, 88, 24, 8, 16) == glyph(font, "F", 11, 1)
    app.send('HT LABEL "A\n')
    assert pixels(machine, 320, 208, 8, 16) == glyph(font, "A", 0, 7)

    def selected(x, letter):
        expected = glyph(font, letter, 10, 1)
        for _ in range(8):
            if pixels(machine, x, 24, 8, 16) == expected:
                return
            machine.step(1_000_000)
        raise AssertionError(f"Missing selected menu label {letter}")

    app.click(76, 14)
    selected(140, "B")
    app.send(events=key(59))
    selected(192, "E")
    app.send(events=key(58))
    selected(140, "B")
    app.quit()


def railball(machine, font):
    machine.await_prompt("/>")
    machine.line("run railball")
    for _ in range(12):
        machine.step(5_000_000)
        machine.console()
        first = color_x(machine, HELMET, 128, 410, 216, 32)
        if first is not None:
            break
    assert first is not None, machine.console()
    assert pixels(machine, 28, 12, 8, 16) == glyph(font, "R", 35, 33)
    before = machine.tool("video_inspect")["v2"]
    machine.step(10_000_000)
    second = color_x(machine, HELMET, 128, 410, 216, 32)
    assert second is not None and second > first, (first, second)
    after = machine.tool("video_inspect")["v2"]
    assert after["frame_published"] > before["frame_published"]
    assert not after["list_error"] and not after["commit_refusals"], after
    attract = pixels(machine, 16, 452, 64, 16)
    tap(machine, ENTER)
    machine.step(12_000_000)
    assert pixels(machine, 16, 452, 64, 16) != attract
    tap(machine, ESCAPE)
    machine.await_prompt("/>")
    assert "exit 0" in machine.console()[-3:]


def main():
    font = Path("build/font8x16.bin").read_bytes()
    mcp, kernel, image = sys.argv[1:]
    with Machine(mcp, kernel, image, "--disk-volatile") as machine:
        logo(machine, font)
    with Machine(mcp, kernel, image, "--disk-volatile") as machine:
        railball(machine, font)
    print("Compact V2 LOGO text, LABEL, input and RAILBALL raster play passed")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
