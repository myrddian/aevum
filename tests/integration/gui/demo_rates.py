# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Measure visible flips at 60 Hz on the minimum V2 configuration."""

import os
from contextlib import contextmanager
from hashlib import sha256

import demos
from demos import Machine, boot_shell, command, desktop, lines, until
from robo_maze import MODE, NOTICE, PICKER, SEED, TICKS, expect, glyphs


def key(m, char):
    m.tool("input_push", word=0x07000000 | ord(char))


def seconds(m, count):
    for _ in range(count):
        m.step(16_000_000)


@contextmanager
def launch(name):
    with Machine("build/cons32-mcp", "build/kernel.c32n", os.environ.get("GUI_DESKTOP_IMAGE", "build/default.img"),
                 "--disk-volatile", "--graphics", "emulator_2", "--tram-input-kib", "64") as m:
        for _ in range(3):
            m.step(50_000_000)
        demos.SHELL = boot_shell(m)
        desktop(m)
        command(m, "run " + name)
        yield m


def shell(m):
    """The boot shell's lines: DESKTOP's TERM console (demos.boot_shell)."""
    return lines(m, demos.SHELL)


def menu(m):
    """Waits for the Lisp demos' menu, which the typed run command reaches through the GUI."""
    until(m, lambda: "Native Lisp demos" in shell(m), tries=20)
    assert "Native Lisp demos" in shell(m), shell(m)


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
        menu(m)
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
                until(m, lambda: m.tool("video_inspect")["width"] == 640, tries=20)
                seconds(m, 6)
            check_picture(m, "e65f01420a4c092fd44f01020833ee242ee91f672ba9359113cde7d41a061a2d")
            key(m, " ")
            changes = flips(m, limit)
            assert len(changes) == moves, (changes, shell(m))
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
            # The prompt reaches TERM's console as it would a text pane's, but the typed keys pass
            # through the GUI, which redraws the TERM window in software on this profile.
            until(m, lambda: shell(m)[-1:] == ["LISP>"], tries=20)
            assert shell(m)[-1] == "LISP>", shell(m)


def ticks(m):
    return int(glyphs(m, TICKS).split()[1])


def factory():
    with launch("robomaze") as m:
        seconds(m, 5)
        expect(m, PICKER, "MAIN MENU")  # the typed run command reaches TERM's shell through the GUI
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
        menu(m)
        key(m, "4")
        seconds(m, 9)
        m.step(4_000_000)
        n = len(flips(m, 1800))
        print("AV workers", n, "flips in 1800 refreshes")
        assert n >= 1350, n
        assert m.tool("sound_measure", clocks=1_600_000)["nonsilent_frames"] > 0
        command(m, "(av-stop)")
        seconds(m, 4)
        assert "(:GRAPHICS-CLOSED :SOUND-CLOSED)" in shell(m), shell(m)
        desktop(m)


if __name__ == "__main__":
    winner()
    factory()
    tunnel()
    workers()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
