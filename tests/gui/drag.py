# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Measure the floating desktop through guest input and the displayed glyph and raster planes."""

import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path

from lisp_demos import Machine

SECOND = 16_000_000
DOWN, UP = 0x03010001, 0x03000001
STEPS = 12
SAMPLE = 10_000


def motion(x, y):
    return 0x02000000 | (y << 10) | x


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


def sample(m, x, y):
    # A vertical outline cell or the published, focused right edge and adjacent body.
    if m.tool("glyph_read", x=x // 8 - 1, y=y // 16 + 2, w=1, h=1)["lines"] == ["|"]:
        return "outline"
    pixels = m.tool("frame_read", x=x - 2, y=y + 36, w=2, h=1)["rows"][0]
    if pixels in ("1d2b53fff1e8", "ffffff000000"):
        controls = m.tool("glyph_read", x=x // 8 - 3, y=y // 16, w=3, h=1)["lines"]
        if controls == ["[X]"]:
            return "window"
    return None


def position(m, origin):
    # Scan the travel range, including positions older than the most
    # recent input. At this height the other five titles are below us.
    cells = m.tool("glyph_read", x=origin // 8, y=8, w=STEPS, h=1)["lines"][0]
    if "|" in cells:
        return cells.rindex("|") + 1
    for base in (8, 0):
        row = m.tool("frame_read", x=origin + 8 * base, y=132, w=8 * min(8, STEPS - base),
                     h=1)["rows"][0]
        for offset in range(len(row), 0, -48):
            if row[offset - 12:offset] in ("1d2b53fff1e8", "ffffff000000"):
                return base + offset // 48
    return 0


def pass_second(m):
    """Steps until the who line shows a new frame rate. The desktop counts the free disk and the frame rate
    once a second, which can cost a drag one frame, so a drag starts just after that and not at a time that
    depends on how long the programs took to load."""
    rate = who = m.tool("glyph_read", x=0, y=47, w=128, h=1)["lines"][0]
    for _ in range(SECOND // 100_000 + 1):
        m.step(100_000)
        who = m.tool("glyph_read", x=0, y=47, w=128, h=1)["lines"][0]
        if who != rate:
            return
    raise AssertionError(who)


def setup(m, six):
    for _ in range(3):
        m.step(50_000_000)
    if six:
        for _ in range(5):
            send(m, 0x01010043, *(0x07000000 | ord(c) for c in "split\n"))
            m.step(18_000_000)
    left = 256 if six else 144
    title = m.tool("glyph_read", x=left // 8, y=6, w=10, h=1)["lines"][0]
    assert title.strip() == "SHELL", (title, m.tool("console_cells", id=1))
    if six:
        assert len(m.tool("console_list")["consoles"]) == 9
        m.tool("console_send", id=4, text="/BIN/TST/FLOOD 300 1\n")
        pass_second(m)
    return left


def run(m, action, six, check, live):
    left = setup(m, six)
    x = left + (460 if action == "resize" else 16)
    send(m, motion(x, 104), DOWN)
    m.step(3_000_000)
    # Present each input 100k clocks before a blank. Sample the first response
    # every 10k clocks, then check all twelve positions at the same phase.
    now = m.tool("cpu_inspect")["clocks"]
    m.step((now * 60 // SECOND + 2) * SECOND // 60 - now - 100_000)
    first = start(m)
    hits = 0
    positions = set()
    latency = None
    elapsed = 0
    for i in range(1, STEPS + 1):
        send(m, motion(x + i * 8, 104))
        right = left + 544 + i * 8
        end = i * SECOND // 60
        while elapsed < end:
            step = min(SAMPLE if latency is None else end - elapsed, end - elapsed)
            m.step(step)
            elapsed += step
            seen = position(m, left + 544)
            if seen and latency is None:
                latency = elapsed
            if elapsed == end and seen:
                hits += seen == i
                positions.add(seen)
    held = cost(m, first)
    first = start(m)
    send(m, UP)
    release = 0
    while sample(m, right, 96) != "window" and release < SECOND:
        m.step(SAMPLE)
        release += SAMPLE
    assert release < SECOND, m.tool("console_cells", id=1)
    m.step(SECOND - release)
    settled = cost(m, first)
    assert sample(m, right, 96) == "window"
    assert not any("error" in s or "TRAP" in s for s in m.tool("console_cells", id=1)["lines"])
    if six:
        assert any(line.strip().isdigit() for line in m.tool("console_cells", id=4)["lines"])
    print(f"{action} windows={6 if six else 1} visible={len(positions)} matched={hits}/{STEPS} "
          f"first={latency} release={release} held={held} settle={settled}", flush=True)
    if check and live:
        assert len(positions) >= STEPS // 2
        assert release <= 3 * SECOND // 60
    elif check:
        assert hits == STEPS and held[1] == 0 and release <= 3 * SECOND // 60
        assert latency is not None and latency <= SECOND // 60
        assert settled[1] == 2 and settled[3] < 1_500_000


def hover(m, check):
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
    result = cost(m, first)
    assert colour() == "07"
    print(f"swatches first highlight={delay} cost={result}", flush=True)
    if check:
        assert result[1] == 2 and result[3] < 10_000


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--image", default="build/gui.img")
    parser.add_argument("--theme", default="FRIENDLY")
    parser.add_argument("--live", action="store_true")
    parser.add_argument("--check", action="store_true")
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
                         "--graphics", "emulator_2", "--disk-volatile") as m:
                run(m, action, six, args.check, args.live)
        if not args.live:
            with Machine("build/aevum-mcp", "build/kernel.c32n", image,
                         "--graphics", "emulator_2", "--disk-volatile") as m:
                hover(m, args.check)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
