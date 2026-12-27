# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Print the visible flips that desktop demos make at 60 Hz (make bench-gui-demo-rates). demos.py checks
their pictures, sound and return to the desktop."""

import os
from contextlib import contextmanager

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
    with Machine("build/aevum-mcp", "build/kernel.c32n", os.environ.get("GUI_DESKTOP_IMAGE", "build/default.img"),
                 "--disk-volatile", "--graphics", "v2") as m:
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
            key(m, " ")
            changes = flips(m, limit)
            print("Maze 3D", len(changes), "of", moves, "moves in", changes[-1], "refreshes")
            key(m, "q")
            seconds(m, 5)
            desktop(m)
            # The first exit also loads COMP.B2 after releasing the display.
            # Keep the display deadline independent of the listener startup.
            # The prompt reaches TERM's console as it would a text pane's, but the typed keys pass
            # through the GUI, which also draws the TERM window.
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


def tunnel():
    with launch("tunnel") as m:
        seconds(m, 5)
        n = len(flips(m, 600))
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


if __name__ == "__main__":
    winner()
    factory()
    tunnel()
    workers()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
