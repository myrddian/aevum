# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Exercise cue jumps on real graphics and sound hardware in the V2 simulator."""

from pathlib import Path
from struct import unpack_from
import sys
from lisp_demos import Machine


def channel(m):
    return m.tool("sound_inspect")["channels"][0]


def publications(m):
    v2 = m.tool("video_inspect")["v2"]
    if v2["commit_refusals"] or v2["upload_refusals"]:
        raise RuntimeError(v2)
    return v2["frame_published"]


def region(m):
    return [m.tool("frame_read", x=x, y=205, w=64, h=64)["rows"] for x in (64, 288, 500)]


def check_tunnel(image, position):
    """Compare the shifted subview with a direct two-axis texture lookup."""
    data = Path("build/GLOW.DAT").read_bytes()
    colors = unpack_from("<256I", data)
    sine = unpack_from("<1024i", data, 1024)
    fields = [unpack_from("<III", data, 5120 + 12*i) for i in range(38)]
    pixels = memoryview(data)[5120 + 12*len(fields) + 2*360*4:]
    angle, depth, circuit = [f[0] for f in fields[2:5]]

    def row(t, y):
        a = 32000 + sine[2*t] * 5
        c = sine[t] * 8
        u = 160 + int(sine[2*t] / 36)
        v = 90 + int(sine[3*t] / 42)
        dx = t//2 + int(sine[3*t] / 23)
        dy = -(2*t + t%30//3)
        result = []
        for x in range(288, 352):
            rx, ry = 2*(x - 320) + 1, 2*(y - 240) + 1
            sx = (u + (a*rx - c*ry)//131072) % 320
            sy = (v + (c*rx + a*ry)//131072) % 180
            offset = sy*320 + sx
            tx = (pixels[angle + offset] + dx) % 64
            ty = (pixels[depth + offset] + dy) % 64
            result.append(f"{colors[pixels[circuit + ty*64 + tx]]:06x}")
        return "".join(result)

    # Presentation follows the audio clock by up to a few queued pictures.
    tick = position * 60 // 11025
    for t in range(tick, tick - 5, -1):
        if all(row(t, 205 + i) == rgb.lower() for i, rgb in enumerate(image)):
            return
    raise RuntimeError("tunnel RGB differs from direct wrapped sampling")


def check(m):
    m.await_prompt("/>")
    m.line("run /DEMO/AFTERGLOW bench")
    m.await_state("music and picture", lambda _: publications(m) > 8, 18)
    # Exercise backward seeks too. The sound channel must start a new segment
    # and the visuals must be moving again once the opening shutter clears.
    previous = publications(m)
    compact = m.tool("video_inspect")["v2"]["inline_cp"]
    for key, bar in zip("123456789r", (0, 8, 18, 28, 38, 48, 60, 72, 82, 0)):
        m.key(key)
        m.step(14_000_000)
        track = channel(m)
        if not track["control"] & 1 or track["start"] != (0 if compact else 22050 * bar):
            raise RuntimeError((key, track))
        if not 8000 <= track["position"] <= 10000 or track["rate"] != 16384:
            raise RuntimeError((key, track))
        image = region(m)
        if key == "3":
            check_tunnel(image[1], track["position"])
        audio = m.tool("sound_measure", clocks=2_000_000)
        if audio["nonsilent_frames"] < 100 or image == region(m):
            raise RuntimeError(f"missing audio or movement at {key}")
        current = publications(m)
        if current <= previous:
            raise RuntimeError(f"no publications at {key}")
        previous = current
        print(f"{key}: bar {bar}, sound and motion verified")
    if compact:
        # The last cue lasts 16 seconds and crosses the ring twice.
        # Verify absolute time and natural completion after these wraps.
        m.key("9")
        for _ in range(13):
            m.step(16_000_000)
        if not channel(m)["control"] & 1:
            raise RuntimeError("early end at a ring boundary")
        m.await_state("final cue", lambda rows: any(s.startswith("AFTERGLOW section 9 frames") for s in rows), 8)
    else:
        m.key("q")
    m.await_line("exit 0", 3)
    if channel(m)["control"] & 1:
        raise RuntimeError("music did not stop")
    publications(m)


if __name__ == "__main__":
    with Machine("build/cons32-mcp", "build/kernel.c32n", "build/afterglow.img",
                 "--disk-volatile", *sys.argv[1:]) as machine:
        check(machine)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
