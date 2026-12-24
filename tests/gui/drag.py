# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Measure dragging on the floating desktop through guest input and the scanned out raster, for make
bench-gui-drag. damage.py, which uses its helpers, checks what a drag shows and leaves."""

import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration" / "gui"))

from cell_text import screen_line  # noqa: E402
from create_screen import motion  # noqa: E402
from lisp_demos import Machine  # noqa: E402

SECOND = 16_000_000
DOWN, UP = 0x03010001, 0x03000001
STEPS = 12
SAMPLE = 10_000
WIDTH = 560  # the boot shell's window, 68 columns with its frame
SHADOW, OUTLINE = 160, 80  # palette indices: the dark half of a window's shadow, and a resize outline


def send(m, *events):
    for event in events:
        m.tool("input_push", word=event)


def start(m):
    m.tool("gfx_profile", action="start")
    m.tool("profile_start", mode="exact")
    return m.tool("video_inspect")["v2"]["frame_started"]


def cost(m, first):
    report = m.tool("profile_stop", from_opcode=69)
    wait = sum(op["clocks"] for op in report["opcodes"] if op["opcode"] == 69)
    busy = report["attributed_clocks"] - wait
    video = m.tool("video_inspect")["v2"]
    assert not video["commit_refusals"] and not video["upload_refusals"], video
    count = video["frame_started"] - first
    profiles = [m.tool("gfx_profile", action="read", back=i, count=1)["profile"] for i in range(count)]
    edges = sum(p["cost"] for p in profiles)
    traffic = sum(p["total"]["vram"] for p in profiles)
    return busy, count, edges, traffic


def edge(m, origin, y=132):
    """How many cells right of x = origin the right edge of a window or resize outline is on row y, up to
    STEPS, or None. A window's edge is where its shadow starts."""
    row = b"".join(bytes.fromhex(m.tool("frame_read", layer="raster", x=x, y=y, w=64, h=1)["rows"][0])
                   for x in range(origin - 8, origin + 8 * STEPS + 8, 64))
    if bytes([OUTLINE] * 2) in row:
        return (row.index(bytes([OUTLINE] * 2)) + 2 - 8) // 8
    at = next((i for i, index in enumerate(row) if index >= SHADOW), None)
    return None if at is None else (at - 8) // 8


def title(m, x, y):
    """The title of the window at x, y: beside its left button in Friendly, over that place in Workstation."""
    text = screen_line(m.tool, x // 8 + 1, y // 16, 56)
    return "".join(c if c.isascii() else " " for c in text).strip()


def setup(m, six):
    for _ in range(3):
        m.step(50_000_000)
    if six:
        for _ in range(5):
            send(m, 0x01010043, *(0x07000000 | ord(c) for c in "split\n"))
            m.step(18_000_000)
    left = 256 if six else 144
    assert title(m, left, 96) == "SHELL", (title(m, left, 96), m.tool("console_cells", id=1))
    if six:
        assert len(m.tool("console_list")["consoles"]) == 9
        m.tool("console_send", id=4, text="/BIN/TST/FLOOD 300 1\n")
    return left


def grip(left, action):
    """Where to hold the window at left: its resize button, the fourth from the right, or its title."""
    return left + (WIDTH - 84 if action == "resize" else 40)


def run(m, action, six):
    left = setup(m, six)
    x = grip(left, action)
    send(m, motion(x, 104), DOWN)
    m.step(3_000_000)
    # Present each input 100k clocks before a blank. Sample the first response
    # every 10k clocks, then look at all twelve positions at the same phase.
    now = m.tool("cpu_inspect")["clocks"]
    m.step((now * 60 // SECOND + 2) * SECOND // 60 - now - 100_000)
    first = start(m)
    hits = 0
    positions = set()
    latency = None
    elapsed = 0
    for i in range(1, STEPS + 1):
        send(m, motion(x + i * 8, 104))
        end = i * SECOND // 60
        while elapsed < end:
            step = min(SAMPLE if latency is None else end - elapsed, end - elapsed)
            m.step(step)
            elapsed += step
            seen = edge(m, left + WIDTH)
            if seen and latency is None:
                latency = elapsed
            if elapsed == end and seen:
                hits += seen == i
                positions.add(seen)
    held = cost(m, first)
    first = start(m)
    send(m, UP)
    m.step(SECOND)
    settled = cost(m, first)
    assert edge(m, left + WIDTH) == STEPS, edge(m, left + WIDTH)
    print(f"{action} windows={6 if six else 1} visible={len(positions)} matched={hits}/{STEPS} "
          f"first={latency} held={held} settle={settled}", flush=True)


def hover(m):
    setup(m, False)
    m.tool("console_send", id=4, text="run /DEMO/SWATCHES\n")
    m.step(35_000_000)

    def colour():
        return m.tool("frame_read", x=307, y=184, w=1, h=1, layer="raster")["rows"][0]

    assert colour() == "00"
    first = start(m)
    send(m, motion(328, 184))
    delay = 0
    while delay < SECOND and colour() != "07":
        m.step(SAMPLE)
        delay += SAMPLE
    assert delay < SECOND, m.tool("console_cells", id=1)
    m.step(SECOND - delay)
    print(f"swatches first highlight={delay} cost={cost(m, first)}", flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--image", default="build/gui.img")
    parser.add_argument("--theme", default="FRIENDLY")
    parser.add_argument("--live", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        image = Path(tmp) / "gui.img"
        shutil.copyfile(args.image, image)
        mode = "LIVE" if args.live else "OUTLINE"
        cfg = Path(tmp) / "boot.cfg"
        cfg.write_text(f"SESSION=/BIN/GUI\nUSER=USER\nTHEME={args.theme}\nDESKTOP=ON\nDRAG={mode}\nRESIZE={mode}\n")
        subprocess.run(["build/aevum-disk", image, "write", cfg, "/SYS/BOOT.CFG"],
                       stdout=subprocess.DEVNULL, check=True)
        print(args.theme, mode, "edges, tuples = (CPU excluding WAITIRQ, starts, graphics edges, VRAM bytes)")
        for action, six in [("move", False), ("resize", False), ("move", True)]:
            with Machine("build/aevum-mcp", "build/kernel.c32n", image,
                         "--graphics", "v2", "--disk-volatile") as m:
                run(m, action, six)
        if not args.live:
            with Machine("build/aevum-mcp", "build/kernel.c32n", image,
                         "--graphics", "v2", "--disk-volatile") as m:
                hover(m)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
