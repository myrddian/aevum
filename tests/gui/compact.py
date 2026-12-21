# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Exercise the compact desktop via the hardware mouse and indexed scanout."""

import os

from lisp_demos import Machine

DOWN, UP, ESC = 0x03010001, 0x03000001, 0x0700001B


def motion(x, y):
    # The board reports 640 x 480 absolute positions in all video modes.
    return 0x02000000 | (((y * 479 + 383) // 767) << 10) | ((x * 639 + 511) // 1023)


def run(m):
    def send(*events, clocks=32):
        for event in events:
            m.tool("input_push", word=event)
        while clocks > 0:
            m.step(min(50, clocks) * 1_000_000)
            clocks -= 50
        video = m.tool("video_inspect")
        v2 = video["v2"]
        assert video["width"] == 1024 and v2["inline_cp"] and v2["frame_published"], video
        assert not (v2["list_error"] or v2["commit_refusals"] or v2["upload_refusals"]), v2
        assert not any("error" in line for line in m.console()), m.console()

    def tile(x, y, w=64, h=64):
        rows = m.tool("frame_read", layer="raster", x=x, y=y, w=w, h=h)["rows"]
        return bytes.fromhex("".join(rows))

    def console_size():
        return next(((c["w"], c["h"]) for c in m.tool("console_list")["consoles"] if c["id"] == 4), None)

    # A protected kernel starts the session before its first shell
    # finishes paging in. Wait for the actual prompt and its next draw.
    send(clocks=90)
    for _ in range(10):
        if m.tool("console_cells", id=4)["lines"][1].startswith("/>") and 6 in tile(152, 112):
            break
        send(clocks=8)
    assert "GUI frame DESKTOP" in m.console() and console_size() == (68, 20)
    shell = tile(152, 112)
    assert 6 in shell and 1 in shell, "shell text missing from raster"
    assert len(set(tile(32, 208, 56, 48))) >= 9, "launcher artwork missing"
    background = tile(272, 496)

    # Launch Pixel, then hold and move its complete image on two separate frames.
    send(motion(56, 226), DOWN, UP, clocks=66)
    cat = tile(336, 272)
    assert len(set(cat)) >= 4 and 9 in cat, "Pixel canvas missing"
    send(motion(398, 152), DOWN)
    send(motion(478, 184))
    assert tile(416, 304) == cat
    assert tile(272, 496) == background, "old window left a trail"
    send(motion(637, 184))
    assert tile(576, 304) == cat
    send(UP, motion(967, 666))
    assert tile(576, 304) == cat, "client image changed on drop"

    # Capture a previously obscured terminal. Escape must restore both clients.
    send(motion(238, 103), DOWN)
    send(motion(270, 269))
    assert tile(184, 272) == shell
    send(ESC, UP)
    assert tile(152, 112) == shell
    send(motion(643, 103), DOWN, UP)
    assert tile(576, 304) == cat
    # The shell's taskbar button, the first on the screen's last row, raises it.
    send(motion(139, 760), DOWN, UP)
    assert tile(152, 112) == shell
    send(motion(667, 103), DOWN, UP)
    assert console_size() == (126, 44), console_size()  # zoomed down to the taskbar
    send(motion(988, 24), DOWN, UP)
    assert console_size() == (68, 20)
    send(motion(687, 103), DOWN, UP)
    assert console_size() is None and tile(576, 304) == cat
    send(motion(1023, 767))
    assert tile(1023, 767, 1, 1) == bytes([64]), "mouse cannot reach bottom right"
    print("V2 GUI passed raster text, Pixel, retained moves, Escape, a restore from the taskbar, zoom and edge input")


if __name__ == "__main__":
    with Machine("build/cons32-mcp", "build/kernel.c32n", os.environ.get("GUI_DESKTOP_IMAGE", "build/default.img"),
                 "--disk-volatile", "--graphics", "v2") as guest:
        run(guest)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
