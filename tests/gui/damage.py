# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check what window and object drags show, step by step, and the desktop's repairs after them against a
forced redraw of the same guest state."""

import os
import shutil
import subprocess
import tempfile
from pathlib import Path

from drag import DOWN, STEPS, UP, WIDTH, Machine, edge, grip, motion, screen_line, send, setup, title
from props_window import menu_at

ESC = 0x01010029
PARK = motion(1016, 700)  # where the arrow, which V2 draws in the raster, is in every compared screen
OUTLINE = "50"


def act(m, *events, clocks=3_000_000):
    send(m, *events)
    m.step(clocks)


def command(m, text):
    m.tool("console_send", id=1, events=[0x01010043] + [0x07000000 | ord(c) for c in text + "\n"])
    m.step(12_000_000)


def check_pixels(m):
    # Ignore the bar, whose messages lapse, and the task strip. Compare all 720,896 pixels between,
    # including icon masks, labels and transparent edges, with the pointer parked.
    act(m, PARK)
    return {(x, y): m.tool("frame_read", x=x, y=y, w=64, h=64)["rows"]
            for y in range(16, 720, 64) for x in range(0, 1024, 64)}


def raster(m, x, y):
    return m.tool("frame_read", layer="raster", x=x, y=y, w=1, h=1)["rows"][0]


def frames(m):
    return m.tool("video_inspect")["v2"]["frame_published"]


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
    start = check_pixels(m)
    # An outline shows the new size, 480 x 320, and Escape drops it.
    act(m, motion(620, 104), DOWN, motion(580, 88), motion(540, 72))
    assert raster(m, 144, 300) == raster(m, 623, 300) == OUTLINE != raster(m, 624, 300)
    assert raster(m, 400, 414) == raster(m, 400, 415) == OUTLINE != raster(m, 400, 416)
    assert size(m) == (68, 20)
    act(m, ESC, UP)
    assert check_pixels(m) == start
    # A window follows the pointer into the corner, under the bar, and Escape puts it back.
    act(m, motion(184, 104), DOWN, clocks=8_000_000)
    act(m, motion(3, 1), clocks=8_000_000)
    assert title(m, 0, 16) == "SHELL", title(m, 0, 16)
    act(m, motion(1023, 767))
    act(m, ESC, UP)
    assert check_pixels(m) == start
    act(m, motion(60, 228), DOWN, motion(400, 600))
    assert "Pixel   Drag onto a folder" in screen_line(m.tool, 0, 0, 128), screen_line(m.tool, 0, 0, 128)
    act(m, ESC, UP)
    assert check_pixels(m) == start
    # A menu's shadow is drawn by the GPU, as the menu bar's are. The first menu reads its icons from the disk.
    act(m, motion(60, 228), 0x03010003, 0x03000003, clocks=16_000_000)
    assert menu_at(m, 60, 228).items()[-1] == "Properties...", menu_at(m, 60, 228).items()
    act(m, ESC)
    assert check_pixels(m) == start

    # Cover the launcher strip, move diagonally, then restore and compare
    # each exposed fragment with the independent full composition path.
    act(m, motion(160, 104), DOWN, motion(16, 24), UP)
    compare(m, "FRIENDLY")
    act(m, motion(16, 24), DOWN, motion(80, 104), UP)
    compare(m, "FRIENDLY")
    act(m, motion(80, 104), DOWN, motion(160, 104), UP)
    assert check_pixels(m) == start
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
    act(m, motion(300, 760), DOWN, UP)
    check(256, 160)
    compare(m, "FRIENDLY")


def painter(m):
    setup(m, False)
    command(m, "pixels 320 240 /BIN/TST/PAINTER F")
    # The program keeps streaming whole images while the window follows the pointer.
    act(m, motion(296, 152), DOWN, clocks=8_000_000)
    for i in range(1, 7):
        act(m, motion(296 + i * 16, 168), clocks=8_000_000)
        assert "PAINTER" in title(m, 256 + 16 * i, 160)[:20], title(m, 256 + 16 * i, 160)
    act(m, UP, PARK)
    assert m.tool("frame_read", x=372, y=180, w=1, h=1)["rows"] == ["102030"]
    first = frames(m)
    m.step(2_000_000)
    assert frames(m) > first, "the program stopped"
    # A fully covered producer and a minimised one both keep running, and draw nothing.
    act(m, motion(180, 104), DOWN, UP, PARK, clocks=8_000_000)
    first = frames(m)
    m.step(2_000_000)
    assert frames(m) == first, "a covered window was drawn"
    act(m, motion(300, 760), DOWN, UP)
    assert frames(m) > first
    act(m, motion(612, 168), DOWN, UP, PARK, clocks=8_000_000)
    first = frames(m)
    m.step(2_000_000)
    assert frames(m) == first, "a minimised window was drawn"
    act(m, motion(300, 760), DOWN, UP)
    assert frames(m) > first


def follow(m, action, six):
    """The window's edge, or a resize's outline, is where the pointer has taken it at each step."""
    left = setup(m, six)
    x = grip(left, action)
    act(m, motion(x, 104), DOWN, clocks=8_000_000)
    for i in range(1, STEPS + 1):
        send(m, motion(x + 8 * i, 104))
        for _ in range(16):
            m.step(1_000_000)
            if edge(m, left + WIDTH) == i:
                break
        assert edge(m, left + WIDTH) == i, (action, six, i, edge(m, left + WIDTH))
    act(m, UP, clocks=16_000_000)
    assert edge(m, left + WIDTH) == STEPS, (action, six, edge(m, left + WIDTH))
    video = m.tool("video_inspect")["v2"]
    assert not video["commit_refusals"] and not video["upload_refusals"], video
    assert not any("error" in line or "TRAP" in line for line in m.tool("console_cells", id=1)["lines"])
    if six:
        assert any(line.strip().isdigit() for line in m.tool("console_cells", id=4)["lines"])


def move(m):
    follow(m, "move", False)


def resize(m):
    follow(m, "resize", False)
    assert size(m) == (80, 20), size(m)


def move_six(m):
    follow(m, "move", True)


def live(m):
    setup(m, False)
    act(m, motion(304, 104), DOWN, motion(384, 136), clocks=8_000_000)
    assert title(m, 224, 128) == "SHELL", title(m, 224, 128)
    act(m, ESC, UP, clocks=8_000_000)
    assert title(m, 144, 96) == "SHELL", title(m, 144, 96)
    act(m, motion(620, 104), DOWN, motion(700, 136), clocks=8_000_000)
    assert size(m) == (78, 22)
    act(m, ESC, UP, clocks=8_000_000)
    assert size(m) == (68, 20)


LIVE = "SESSION=/BIN/GUI\nDESKTOP=ON\nTHEME={}\nDRAG=LIVE\nRESIZE=LIVE\n"


with tempfile.TemporaryDirectory() as tmp:
    image = Path(tmp) / "desktop.img"
    shutil.copyfile(os.environ.get("GUI_DESKTOP_IMAGE", "build/gui.img"), image)
    subprocess.run(["build/aevum-disk", image, "put", "build/gui-probe", "/WORK/PROBE"], check=True)
    cfg = Path(tmp) / "boot.cfg"
    tests = [(None, (desktop, patch, painter, move, resize, move_six)),
             ("FRIENDLY", (move, resize, move_six)), ("WORK", (live,))]
    for theme, checks in tests:
        if theme:
            cfg.write_text(LIVE.format(theme))
            subprocess.run(["build/aevum-disk", image, "write", cfg, "/SYS/BOOT.CFG"], check=True)
        for test in checks:
            with Machine("build/aevum-mcp", "build/kernel.c32n", image,
                         "--graphics", "v2", "--disk-volatile") as guest:
                test(guest)
                print("live" if theme else "outline", test.__name__, "damage checks passed", flush=True)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
