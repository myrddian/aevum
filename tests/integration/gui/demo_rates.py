# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Measure visible flips at 60 Hz on the minimum V2 configuration."""

from contextlib import contextmanager
from hashlib import sha256

from demos import Machine, command, desktop, lines
from robo_maze import MODE, NOTICE, PICKER, SEED, TICKS, expect, glyphs


def key(m, char):
    m.tool("input_push", word=0x07000000 | ord(char))


def seconds(m, count):
    for _ in range(count):
        m.step(16_000_000)


@contextmanager
def launch(name):
    with Machine("build/cons32-mcp", "build/kernel.c32n", "build/default.img",
                 "--disk-volatile", "--graphics", "emulator_2", "--tram-input-kib", "64") as m:
        for _ in range(3):
            m.step(50_000_000)
        desktop(m)
        command(m, "run " + name)
        yield m


def flips(m, count):
    start = video = m.tool("video_inspect")
    changes = []
    for i in range(count):
        old = video["v2"]
        m.step(266_667 if i % 3 != 2 else 266_666)
        video = m.tool("video_inspect")
        # One visible frame even if both planes flipped. Ignore upload-only commits.
        if any(video["v2"][plane] != old[plane] for plane in ("raster_front", "scene_front")):
            changes.append(i + 1)
    assert video["frame"] - start["frame"] == count
    assert video["width"] == start["width"]
    for field in ("commit_refusals", "upload_refusals"):
        assert video["v2"][field] == start["v2"][field], (field, video)
    return changes


def check_picture(m, expected):
    # Original LIBGFX winner, concatenated in 64x64 frame_read blocks.
    rgb = sha256()
    for y in range(0, 480, 64):
        for x in range(0, 640, 64):
            rows = m.tool("frame_read", x=x, y=y, w=64, h=min(64, 480 - y))["rows"]
            rgb.update(bytes.fromhex("".join(rows)))
    assert rgb.hexdigest() == expected, rgb.hexdigest()


def winner():
    with launch("maze") as m:
        m.step(50_000_000)
        key(m, "2")
        # Native Lisp and the program image page in before first play.
        # Start measuring moves only when the winner picture is visible.
        seconds(m, 9)
        for _ in range(12):
            if m.tool("video_inspect")["width"] == 640:
                break
            seconds(m, 1)
        seconds(m, 4)
        for moves, limit in ((32, 140), (4, 24)):
            if moves == 4:
                # Reclaim the display from the same listener, with the original stride.
                command(m, "(mz3-winner 8)")
                seconds(m, 6)
            check_picture(m, "e65f01420a4c092fd44f01020833ee242ee91f672ba9359113cde7d41a061a2d")
            key(m, " ")
            changes = flips(m, limit)
            assert len(changes) == moves, (changes, lines(m, 4))
            print("Maze 3D", moves, "moves in", changes[-1], "refreshes")
            # The sampled route leaves different markers on the double-buffered map.
            if moves == 32:
                check_picture(m, "3aecdd3b11b3bf1c48c32080b46d69c483fc372aadb2144d91f5c05000e2ec1f")
            else:
                check_picture(m, "a2473039bd0bd4795d1f693b01d2aa19c2c391aa3c52d899e54280cfb1108d07")
            key(m, "q")
            seconds(m, 5)
            desktop(m)
            # The first exit also loads COMP.B2 after releasing the display.
            # Keep the display deadline independent of the listener startup.
            if moves == 32:
                # The protected cold load needs a fifth quarter-second on the
                # minimum V2 machine. Only the first prompt gets this allowance.
                for _ in range(5):
                    if lines(m, 4)[-1:] == ["LISP>"]:
                        break
                    m.step(4_000_000)
            assert lines(m, 4)[-1] == "LISP>", lines(m, 4)


def ticks(m):
    return int(glyphs(m, TICKS).split()[1])


def factory():
    with launch("robomaze") as m:
        seconds(m, 5)
        key(m, "n")
        expect(m, PICKER, "NEW GAME")
        key(m, "1")
        expect(m, MODE, "PAUSED", steps=120, clocks=8_000_000)
        key(m, "g")
        expect(m, NOTICE, "New run seed")
        command(m, "217")
        expect(m, SEED, "SEED  217")
        key(m, " ")
        seconds(m, 1)
        start = ticks(m)
        n = len(flips(m, 600))
        decisions = ticks(m) - start
        print("Robo Maze", n, "flips and", decisions, "decisions in 600 refreshes")
        assert n >= 250 and decisions >= 75, (n, decisions)
        assert "AUTONOMOUS" in glyphs(m, MODE)
        key(m, " ")
        expect(m, MODE, "PAUSED")


def tunnel():
    with launch("tunnel") as m:
        seconds(m, 5)
        n = len(flips(m, 600))
        assert n == 600, n
        print("TUNNEL", n, "flips in 600 refreshes")


def workers():
    with launch("maze") as m:
        m.step(50_000_000)
        key(m, "4")
        seconds(m, 9)
        m.step(4_000_000)
        n = len(flips(m, 1800))
        print("AV workers", n, "flips in 1800 refreshes")
        assert n >= 1350, n
        assert m.tool("sound_measure", clocks=1_600_000)["nonsilent_frames"] > 0
        command(m, "(av-stop)")
        seconds(m, 4)
        assert "(:GRAPHICS-CLOSED :SOUND-CLOSED)" in lines(m, 4), lines(m, 4)
        desktop(m)


if __name__ == "__main__":
    winner()
    factory()
    tunnel()
    workers()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
