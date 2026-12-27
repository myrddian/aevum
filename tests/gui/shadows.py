# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check the compact PP shadow on both pages, including occlusion and clipping."""

import shutil
import subprocess
import tempfile
from pathlib import Path

from compact import ESC
from compact_bench import DOWN, IMAGE, UP, guest, motion, pixels, send, settle


def act(m, x, y, *buttons):
    send(m, motion(x, y), *buttons)
    settle(m, 1)


def edges(m, x, y):
    # Include all three corners and the outer pixel beyond each edge.
    return (pixels(m, x + 560, y, 9, 16), pixels(m, x, y + 352, 16, 9),
            pixels(m, x + 552, y + 344, 17, 17), pixels(m, x + 560, y + 112, 9, 64))


def badge(m, x, y, *buttons):
    act(m, x, y, *buttons)
    event = motion(x, y)
    left = ((event & 1023) * 1023 + 319) // 639
    top = (((event >> 10) & 1023) * 767 + 239) // 479
    assert pixels(m, left, top, 1, 1) == bytes([64]), "pointer hotspot moved"
    return pixels(m, left + 5, top + 8, 11, 11)


def controls(m):
    title = pixels(m, 608, 96, 64, 32)
    move = badge(m, 240, 104)
    resize = badge(m, 620, 104)
    assert move != resize and 80 in move and 80 in resize
    assert 84 in badge(m, 644, 104)
    zoom = badge(m, 668, 104)
    assert 91 in zoom and 87 in badge(m, 692, 104)
    # Keep the resize cue over the client until Escape cancels the gesture.
    act(m, 620, 104, DOWN)
    assert badge(m, 580, 226) == resize
    assert 80 not in badge(m, 580, 226, ESC, UP)
    assert pixels(m, 608, 96, 64, 32) == title, "badge left a trail"
    act(m, 668, 104, DOWN, UP)
    assert 80 not in badge(m, 240, 24), "maximised title cannot move"
    restore = badge(m, 988, 24)
    assert 91 in restore and restore != zoom


def overlay(m):
    initial = edges(m, 144, 96)
    # The shell's taskbar button on the screen's last row: its light is mint while it is focused.
    assert 80 in pixels(m, 134, 755, 14, 10)
    act(m, 643, 103, DOWN, UP)
    assert 84 in pixels(m, 134, 755, 14, 10), "a minimised window's light is not amber"
    paper = edges(m, 144, 96)
    # First eight columns are shaded. Wallpaper indices are 32..63.
    for y in range(64):
        for x in range(9):
            i = y * 9 + x
            original = paper[3][i]
            assert 32 <= original <= 63
            assert initial[3][i] == original + (160 if x < 4 else 80 if x < 8 else 0)
    # Its taskbar button shows it again.
    act(m, 139, 760, DOWN, UP)
    assert edges(m, 144, 96) == initial
    # Cross the shadow on both pages, then move away. Restoring the
    # cursor must restore the shaded colour, including at odd origins.
    for x in (705, 709, 810, 840):
        act(m, x, 214)
    assert edges(m, 144, 96) == initial
    act(m, 240, 104, DOWN)
    act(m, 328, 136)
    moved = edges(m, 232, 128)
    act(m, 328, 136, UP)
    assert edges(m, 232, 128) == moved, "shadow changed on drop"
    # Slide to the bottom-right limit, above the taskbar on the screen's last row, which stays intact
    # while the window and its shadow reach the row above it.
    chrome = pixels(m, 960, 752, 64, 16)
    above = pixels(m, 960, 736, 64, 16)
    act(m, 328, 136, DOWN)
    act(m, 928, 615)
    assert pixels(m, 960, 752, 64, 16) == chrome, "the window covers the taskbar"
    act(m, 928, 615, UP)
    assert pixels(m, 960, 752, 64, 16) == chrome, "the window covers the taskbar"
    assert pixels(m, 960, 736, 64, 16) != above, "the window stops short of the taskbar"
    assert edges(m, 144, 96)[:2] == paper[:2], "old shadow left a trail"


def stack(m):
    act(m, 50, 65, DOWN, UP)
    # Wait for the new TERM to paint its body over the first shell.
    for _ in range(6):
        if set(pixels(m, 704, 225, 8, 64)) == {1}:
            break
        settle(m, 1)
    # The second shell covers the first shell's bottom and right shadows.
    assert set(pixels(m, 704, 225, 8, 64)) == {1}
    assert set(pixels(m, 400, 448, 64, 8)) == {1}
    # Move it to cast across the body of the first shell.
    act(m, 330, 150, DOWN)
    act(m, 178, 150)
    moving = pixels(m, 664, 225, 8, 64)
    assert moving == (bytes([177]) * 4 + bytes([97]) * 4) * 64
    act(m, 178, 150, UP)
    assert pixels(m, 664, 225, 8, 64) == moving
    # Exercise the maximum stack and the clipper with overlapping shadows.
    # Each opens before the next click. The desktop drops a click it handles within half a second of the
    # last, as a double click's second (folders.HC), and a TERM that starts can bring two that close. The
    # shells are TERM windows (TERM=ON), whose consoles TERM makes once its window is open.
    for count in range(6, 16):
        act(m, 50, 65, DOWN, UP)
        for _ in range(8):
            if len(m.tool("console_list")["consoles"]) == count:
                break
            settle(m, 1)
        assert len(m.tool("console_list")["consoles"]) == count


def disabled(build, directory):
    disk = directory / "plain.img"
    cfg = directory / "BOOT.CFG"
    shutil.copyfile(IMAGE, disk)
    cfg.write_text("SESSION=/BIN/GUI\nTHEME=FRIENDLY\nDESKTOP=ON\nSHADOWS=OFF\n")
    subprocess.run([build / "aevum-disk", disk, "write", cfg, "/SYS/BOOT.CFG"], check=True)
    with guest(build, disk) as m:
        settle(m, 8)
        before = edges(m, 144, 96)
        assert set(pixels(m, 340, 220, 16, 16)) == {1}
        act(m, 643, 103, DOWN, UP)
        # The corner sample straddles the window itself. Compare only
        # the strips that remain wallpaper when shadows are disabled.
        after = edges(m, 144, 96)
        assert all(before[i] == after[i] for i in (0, 1, 3))


if __name__ == "__main__":
    for check in (controls, overlay, stack):
        with guest(Path("build")) as machine:
            settle(machine, 8)
            check(machine)
    with tempfile.TemporaryDirectory() as tmp:
        disabled(Path("build"), Path(tmp))
    print("V2 desktop passed pointer badges, task lights, shadows, clipping above the taskbar and twelve shells")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
