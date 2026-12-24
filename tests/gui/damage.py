# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check desktop repairs against a forced redraw of the same guest state."""

import os
import shutil
import subprocess
import tempfile
from pathlib import Path

from drag import DOWN, UP, Machine, motion, send, setup

ESC = 0x01010029


def act(m, *events, clocks=3_000_000):
    send(m, *events)
    m.step(clocks)


def command(m, text):
    m.tool("console_send", id=1, events=[0x01010043] + [0x07000000 | ord(c) for c in text + "\n"])
    m.step(12_000_000)


def glyphs(m):
    return [row for y in range(1, 45, 4)
            for row in m.tool("glyph_read", x=0, y=y, w=128, h=4)["cells"]]


def check_pixels(m):
    # Ignore the clock, task strip and command history. Compare all 720,896
    # composed desktop pixels, including icon masks, labels and transparent edges.
    return {(x, y): m.tool("frame_read", x=x, y=y, w=64, h=64)["rows"]
            for y in range(16, 720, 64) for x in range(0, 1024, 64)}


def compare(m, theme):
    before = check_pixels(m)
    command(m, "theme " + theme)
    after = check_pixels(m)
    for tile in before:
        if before[tile] != after[tile]:
            for i, (a, b) in enumerate(zip(before[tile], after[tile])):
                if a != b:
                    j = next(k for k in range(0, len(a), 6) if a[k:k+6] != b[k:k+6])
                    raise AssertionError((tile[0] + j // 6, tile[1] + i, a[j:j+6], b[j:j+6]))


def size(m):
    shell = next(c for c in m.tool("console_list")["consoles"] if c["id"] == 4)
    return shell["w"], shell["h"]


def desktop(m):
    setup(m, False)
    start = glyphs(m)
    frame = m.tool("video_inspect")["v2"]["frame_started"]
    act(m, motion(604, 104), DOWN, motion(564, 88), motion(524, 72))
    assert "464 x 304" in m.tool("glyph_read", x=18, y=6, w=24, h=1)["lines"][0]
    assert size(m) == (68, 20)
    act(m, ESC, UP)
    assert glyphs(m) == start
    act(m, motion(160, 104), DOWN, motion(3, 1))
    assert m.tool("glyph_read", x=0, y=1, w=4, h=1)["lines"] == ["+---"]
    act(m, motion(1023, 767))
    act(m, ESC, UP)
    assert glyphs(m) == start
    act(m, motion(60, 228), DOWN, motion(400, 248))
    assert "PIXEL" in m.tool("glyph_read", x=52, y=16, w=16, h=1)["lines"][0]
    act(m, ESC, UP)
    assert glyphs(m) == start
    assert m.tool("video_inspect")["v2"]["frame_started"] == frame
    # A menu's shadow is drawn by the GPU, as the menu bar's are.
    act(m, motion(60, 228), 0x03010003, 0x03000003)
    rows = m.tool("glyph_read", x=0, y=12, w=40, h=10)["lines"]
    assert "Properties..." in "".join(rows), rows
    act(m, ESC)
    assert glyphs(m) == start

    # Cover the launcher strip, move diagonally, then restore and compare
    # each exposed fragment with the independent full composition path.
    act(m, motion(160, 104), DOWN, motion(16, 24), UP)
    compare(m, "FRIENDLY")
    act(m, motion(16, 24), DOWN, motion(80, 104), UP)
    compare(m, "FRIENDLY")
    act(m, motion(80, 104), DOWN, motion(160, 104), UP)
    assert glyphs(m) == start
    compare(m, "FRIENDLY")
    command(m, "split")
    act(m, motion(272, 152), DOWN, motion(216, 72), UP)
    compare(m, "FRIENDLY")
    command(m, "theme WORK")
    act(m, motion(216, 72), DOWN, motion(24, 56), UP)
    compare(m, "WORK")
    act(m, motion(24, 56), DOWN, motion(488, 376), UP)
    compare(m, "WORK")
    assert not any("error" in line or "TRAP" in line for line in m.tool("console_cells", id=1)["lines"])


def patch(m):
    setup(m, False)
    m.tool("console_send", id=4, text="run /WORK/PROBE patch\n")
    m.step(35_000_000)

    def check(x, y):
        line = m.tool("frame_read", x=x+2, y=y+4, w=7, h=1)["rows"][0]
        assert line == "1d2b53" + "ff004d" * 5 + "1d2b53", line
        assert m.tool("frame_read", x=x+63, y=y+31, w=1, h=1)["rows"] == ["29adff"]

    check(256, 160)
    act(m, motion(272, 152), DOWN, motion(16, 24), UP)
    check(0, 32)
    compare(m, "FRIENDLY")
    act(m, motion(16, 24), DOWN, motion(272, 152), UP)
    act(m, motion(160, 104), DOWN, UP)
    act(m, motion(272, 744), DOWN, UP)
    check(256, 160)
    compare(m, "FRIENDLY")


def painter(m):
    setup(m, False)
    command(m, "pixels 320 240 /BIN/TST/PAINTER F")
    # A full 76,800-byte upload already costs more than one refresh.
    # Keep this program running while the GUI tracks its outline.
    act(m, motion(272, 152), DOWN, motion(304, 168))
    assert m.tool("glyph_read", x=36, y=10, w=3, h=1)["lines"] == ["+--"]
    first = m.tool("video_inspect")["v2"]["frame_started"]
    for i in range(1, 7):
        act(m, motion(304 + i * 8, 168), clocks=300_000)
        assert m.tool("glyph_read", x=36 + i, y=10, w=3, h=1)["lines"] == ["+--"]
    assert m.tool("video_inspect")["v2"]["frame_started"] == first
    act(m, UP)
    assert m.tool("video_inspect")["v2"]["frame_started"] > first
    assert m.tool("frame_read", x=340, y=180, w=1, h=1)["rows"] == ["102030"]
    # A fully covered producer and a minimised one both keep running.
    act(m, motion(160, 104), DOWN, UP)
    first = m.tool("video_inspect")["v2"]["frame_started"]
    m.step(2_000_000)
    assert m.tool("video_inspect")["v2"]["frame_started"] == first
    act(m, motion(272, 744), DOWN, UP)
    assert m.tool("video_inspect")["v2"]["frame_started"] > first
    act(m, motion(596, 168), DOWN, UP)
    first = m.tool("video_inspect")["v2"]["frame_started"]
    m.step(2_000_000)
    assert m.tool("video_inspect")["v2"]["frame_started"] == first
    act(m, motion(272, 744), DOWN, UP)
    assert m.tool("video_inspect")["v2"]["frame_started"] > first


def live(m):
    setup(m, False)
    act(m, motion(160, 104), DOWN, motion(240, 136))
    assert "SHELL" in m.tool("glyph_read", x=28, y=8, w=12, h=1)["lines"][0]
    act(m, ESC, UP)
    assert "SHELL" in m.tool("glyph_read", x=18, y=6, w=12, h=1)["lines"][0]
    act(m, motion(604, 104), DOWN, motion(684, 136))
    assert size(m) == (78, 22)
    act(m, ESC, UP)
    assert size(m) == (68, 20)


with tempfile.TemporaryDirectory() as tmp:
    image = Path(tmp) / "desktop.img"
    shutil.copyfile(os.environ.get("GUI_DESKTOP_IMAGE", "build/gui.img"), image)
    subprocess.run(["build/aevum-disk", image, "put", "build/gui-probe", "/WORK/PROBE"], check=True)
    for test in (desktop, patch, painter, live):
        if test == live:
            cfg = Path(tmp) / "boot.cfg"
            cfg.write_text("SESSION=/BIN/GUI\nDESKTOP=ON\nTHEME=WORK\nDRAG=LIVE\nRESIZE=LIVE\n")
            subprocess.run(["build/aevum-disk", image, "write", cfg, "/SYS/BOOT.CFG"], check=True)
        with Machine("build/aevum-mcp", "build/kernel.c32n", image,
                     "--graphics", "emulator_2", "--disk-volatile") as guest:
            test(guest)
            print(test.__name__, "damage checks passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
