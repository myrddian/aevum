# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check LIQUID's published frames and interactive effects on the V2 machine."""

from pathlib import Path
from struct import unpack_from
import sys

from lisp_demos import Machine

PERIOD = 512


def inspect(m):
    video = m.tool("video_inspect")
    v2 = video["v2"]
    if v2["commit_refusals"] or v2["upload_refusals"]:
        raise RuntimeError(v2)
    return video["frame"], v2["frame_published"]


def bench(m):
    m.line("run /DEMO/LIQUID bench")
    # Sample more often than one blank. Ignore the initial display bind.
    frames = []
    _, last = inspect(m)
    for _ in range(1200):
        m.step(200_000)
        frame, published = inspect(m)
        if last != published:
            if published != last + 1:
                raise RuntimeError(f"missed publication {last} to {published}")
            frames.append(frame)
            last = published
        if len(frames) >= PERIOD + 1 and "exit 0" in m.console():
            break
    m.await_line("exit 0", 2)
    line = next(row for row in m.console() if row.startswith(f"LIQUID {PERIOD} frames"))
    # The warm-up and one complete motion cycle follow the display bind.
    frames = frames[-(PERIOD + 1):]
    if len(frames) != PERIOD + 1 or any(b != a + 1 for a, b in zip(frames, frames[1:])):
        raise RuntimeError(f"unexpected frame cadence {frames}")
    print(line, "in", frames[-1] - frames[0], "refreshes")
    m.line("run /DEMO/LIQUID cost")
    m.await_state("serial frame costs", lambda rows: any(
        row.startswith("LIQUID device ") for row in rows), 50)
    print(next(row for row in m.console() if row.startswith("LIQUID device ")))
    m.await_line("exit 0", 2)
    inspect(m)


def check_picture(m, n):
    """Evaluate the sampled frame independently of the guest PP and Copper."""
    art = Path("build/LIQUID.DAT").read_bytes()
    palette = list(unpack_from("<256I", art))
    moves = unpack_from("<1920I", art, 1024)
    sine = unpack_from("<512i", art, 8704)
    city = memoryview(art)[10752:]
    fields = city[640 * 480:]
    size = 224 * 224
    scroll = unpack_from("<480I", fields, 3 * size + n % 32 * 1920)
    left = 208 + int(187 * sine[2 * n % 512] / 1024)
    top = 124 + int(83 * sine[3 * n % 512] / 1024)
    for row in range(0, 480, 48):
        tiles = [m.tool("frame_read", x=x, y=row, w=64, h=48)["rows"] for x in range(0, 640, 64)]
        for y, columns in enumerate(zip(*tiles), row):
            palette[1], palette[2] = moves[4 * y + 1], moves[4 * y + 3]
            scan = city[y * 640:(y + 1) * 640]
            indices = bytearray(scan[scroll[y]:]) + scan[:scroll[y]]
            if top <= y < top + 224:
                for x in range(224):
                    i = (y - top) * 224 + x
                    mask = fields[2 * size + i]
                    if mask == 1:
                        indices[left + x] = city[(top + fields[size + i]) * 640 + left + fields[i]]
                    elif mask:
                        indices[left + x] = mask
            if "".join(columns).lower() != "".join(f"{palette[i]:06x}" for i in indices):
                raise RuntimeError(f"unexpected composited pixels at frame {n}, row {y}")


def check(m):
    m.line("run /DEMO/LIQUID")
    m.await_state("moving sphere", lambda _: inspect(m)[1] > 12)
    m.key(" ")
    m.step(2_000_000)
    _, frozen = inspect(m)
    # Only the initial display bind precedes picture zero.
    check_picture(m, frozen - 2)

    def sky():
        return m.tool("frame_read", x=0, y=1, w=1, h=32)["rows"]

    gradient = sky()
    m.key("c")
    m.step(2_000_000)
    if len(set(gradient)) < 24 or sky().count("401766") < 30 or inspect(m)[1] != frozen:
        raise RuntimeError("pause or Copper gradient toggle failed")
    m.key("c")
    m.step(2_000_000)
    if sky() != gradient:
        raise RuntimeError("Copper did not restore the sky")
    m.key("g ")
    m.step(3_000_000)
    if inspect(m)[1] <= frozen or m.tool("video_inspect")["v2"]["commit_cost"] >= 130_000:
        raise RuntimeError("lens did not switch off")
    m.key("g")
    m.step(3_000_000)
    if m.tool("video_inspect")["v2"]["commit_cost"] < 150_000:
        raise RuntimeError("lens did not resume")
    m.key("q")
    m.await_line("exit 0", 3)
    inspect(m)
    print("LIQUID RGB frame, pause, Copper, lens, resume and exit passed")


if __name__ == "__main__":
    with Machine("build/cons32-mcp", "build/kernel.c32n", "build/liquid.img",
                 "--disk-volatile", *sys.argv[2:]) as machine:
        machine.await_prompt("/>")
        (bench if sys.argv[1] == "bench-liquid" else check)(machine)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
