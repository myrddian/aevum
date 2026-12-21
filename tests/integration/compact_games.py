# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Exercise compact LOGO and RAILBALL through the real shell and raster."""

from pathlib import Path
import sys

from gui.logo import Logo, key
from lisp_demos import Machine
from railball import FRAME, HELMET, PUCK, SPACE, check_mute_and_exit, color_x, take_puck, tap, video


def pixels(machine, x, y, width, height):
    rows = machine.tool("frame_read", layer="raster", x=x, y=y, w=width, h=height)["rows"]
    return b"".join(bytes.fromhex(row) for row in rows)


def glyph(font, ch, ink, paper):
    start = ord(ch) * 16
    return bytes(ink if row & (128 >> bit) else paper
                 for row in font[start:start + 16] for bit in range(8))


def await_glyph(machine, font, x, y, letter, ink, paper):
    expected = glyph(font, letter, ink, paper)
    for _ in range(8):
        if pixels(machine, x, y, 8, 16) == expected:
            return
        machine.step(1_000_000)
    raise AssertionError(f"Missing glyph {letter} at {x},{y}")


def logo(machine, font):
    machine.await_prompt("/>")
    machine.line("cd bin")
    machine.step(3_000_000)
    app = Logo(machine, "shell")
    assert pixels(machine, 88, 24, 8, 16) == glyph(font, "F", 11, 1)
    app.send('HT LABEL "A\n')
    await_glyph(machine, font, 320, 208, "A", 0, 7)

    def selected(x, letter):
        await_glyph(machine, font, x, 24, letter, 10, 1)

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
    before = video(machine)["v2"]["frame_published"]
    machine.step(7 * FRAME)
    second = color_x(machine, HELMET, 128, 410, 216, 32)
    assert second is not None and second > first, (first, second)
    machine.step(53 * FRAME)
    demo = video(machine)["v2"]["frame_published"]
    assert demo - before >= 59, f"demo published {demo - before} frames in one second"
    attract = pixels(machine, 16, 452, 64, 16)
    take_puck(machine, compact=True)
    assert pixels(machine, 16, 452, 64, 16) != attract
    tap(machine, SPACE)
    machine.step(18 * FRAME)
    assert color_x(machine, PUCK, 410, 625, 228, 40) is not None, "shot did not reach goal area"
    after = video(machine)["v2"]
    # Three seconds of count-in, then 18 frames each for the dash and shot.
    assert after["frame_published"] - demo >= 213, after
    assert not after["list_error"] and not after["commit_refusals"], after
    check_mute_and_exit(machine)


def main():
    font = Path("build/font8x16.bin").read_bytes()
    mcp, kernel, image = sys.argv[1:]
    with Machine(mcp, kernel, image, "--disk-volatile") as machine:
        logo(machine, font)
    with Machine(mcp, kernel, image, "--disk-volatile") as machine:
        railball(machine, font)
    print("V2 LOGO text, LABEL, input and RAILBALL raster play passed")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
