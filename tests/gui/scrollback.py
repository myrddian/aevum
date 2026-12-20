# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Read the compact console back from indexed scanout, and check that an idle desktop publishes
nothing. V2 has no who line, so no frame counter to read."""

import tempfile
from pathlib import Path

from compact_bench import DOWN, UP, CLOCK, frames, guest, keys, load_disk, motion, pixels, send, settle

BUILD = Path("build")
FONT = (BUILD / "font8x16.bin").read_bytes()
DIGITS = {FONT[16 * i:16 * i + 16]: chr(i) for i in range(32, 127)}


def text(m, x, y, length):
    def glyph(left):
        data = pixels(m, left, y, 8, 16)
        bits = bytes(sum((p != data[0]) << (7 - i) for i, p in enumerate(data[r:r + 8]))
                     for r in range(0, 128, 8))
        return DIGITS.get(bits, "?")
    return "".join(glyph(x + 8 * i) for i in range(length)).rstrip()


def top(m):
    return text(m, 152, 112, 4)


def action(m, *events):
    send(m, *events)
    m.step(CLOCK // 2)


def shift(key):
    return 0x010100e1, 0x01010000 | key, 0x010000e1, 0x01000000 | key


def idle(m):
    """Idle, the desktop publishes no frame; the pointer moving publishes them; idle again, none."""
    settle(m, 8)
    assert top(m) == "CONS"
    published = settle(m)["v2"]["frame_published"]
    assert settle(m)["v2"]["frame_published"] == published, "idle feedback loop"
    for i in frames(m, 150):
        send(m, motion(740 + i % 160, 602))
    moved = settle(m)["v2"]["frame_published"]
    assert moved >= published + 100, (published, moved)
    assert settle(m)["v2"]["frame_published"] == moved, "idle feedback loop after motion"


def history(m):
    m.tool("console_send", id=4, text="/BIN/TST/FLOOD 200 1\n")
    settle(m, 2)
    action(m, *shift(75))
    first = top(m)
    assert first.isdigit()
    settle(m)
    assert top(m) == first, "new output displaced the viewport"
    assert m.tool("console_cells", id=4)["lines"][-2:] == ["200", "/>"]
    action(m, *shift(77))
    assert top(m) == "182"
    action(m, motion(700, 120), DOWN, UP)
    assert top(m) == "181" and text(m, 152, 416, 4) == "200"
    action(m, motion(700, 280), DOWN, UP)
    assert top(m) == "162"
    action(m, motion(700, 377), DOWN, motion(800, 80))
    assert top(m) == "54", "oldest of 128 retained lines"
    action(m, motion(815, 480), UP)
    assert top(m) == "182"
    action(m, motion(350, 230), 0x03010006, 0x03000006)
    assert top(m) == "179"
    action(m, *shift(74))
    assert top(m) == "54"
    action(m, *keys("a"))
    assert top(m) == "182" and text(m, 152, 416, 4) == "/> a"
    settle(m)


def attributes(m):
    settle(m, 8)
    m.tool("console_send", id=4, text="/BIN/TST/LOAD colours\n")
    settle(m, 4)
    # FRIENDLY remaps both halves of each console attribute. Contrast
    # replaces equal ink and paper with normal ink, then normal paper.
    palette = [1, 12, 3, 12, 8, 2, 4, 6, 5, 12, 11, 12, 14, 13, 10, 7]
    glyph = FONT[65 * 16:66 * 16]
    for attr in range(256):
        ink, paper = palette[attr & 15], palette[attr >> 4]
        if ink == paper:
            ink = 6 if paper != 6 else 1
        expected = bytes(ink if row & (128 >> bit) else paper for row in glyph for bit in range(8))
        got = pixels(m, 160 + 8 * (attr % 16), 112 + 16 * (attr // 16), 8, 16)
        assert got == expected, (attr, set(got), set(expected))


if __name__ == "__main__":
    with guest(BUILD) as machine:
        idle(machine)
        history(machine)
    with tempfile.TemporaryDirectory() as tmp, guest(BUILD, load_disk(BUILD, tmp)) as machine:
        attributes(machine)
    print("V2 console passed an idle desktop, anchored history, arrows, paging, thumb, wheel and 256 attributes")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
