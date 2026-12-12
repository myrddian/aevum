# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Run the native scene and independent raw-list guests on the minimum V2."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from lisp_demos import Machine


def expected(width, height, phase):
    """Reference RGB after 0, 4 or 8 ticks of scrolling, independent of descriptor encoding."""
    colors = [bytes.fromhex(c) for c in "142437 213b50 36546a ff5b48 ffcc66 4cdbc1 f9fbff".split()]
    ticks = phase * 4
    rows = []
    for parity in range(2):
        pattern = bytearray()
        for x in range(16):
            lower = ((x + ticks) // 8 + parity) % 2
            upper = ((x + 3 * ticks) // 8) % 2
            pattern.extend(colors[lower if upper else 2])
        rows.append(pattern * (width // 16))
    frame = [rows[y // 8 % 2].copy() for y in range(height)]
    for i in range(16):
        left = i * (width - 16) // 15 + (ticks if i == 0 else max(0, ticks - 4))
        top = i * (height - 16) // 15
        for y in range(16):
            for x in range(min(16, width - left)):
                offset = (left + x) * 3
                frame[top + y][offset:offset + 3] = colors[3 + x // 8 + 2 * (y // 8)]
    return frame


def compare(machine, width, height, phase):
    frame = expected(width, height, phase)
    for y in range(0, height, 64):
        for x in range(0, width, 64):
            h = min(64, height - y)
            rows = machine.tool("frame_read", x=x, y=y, w=64, h=h)["rows"]
            if len(rows) != h:
                raise RuntimeError("short frame read")
            for dy, rgb in enumerate(rows):
                want = frame[y + dy][3 * x:3 * (x + 64)].hex()
                if rgb.lower() != want:
                    raise RuntimeError(f"phase {phase} at {x},{y + dy}: {rgb} expected {want}")


def run(image, args, width=0, height=0, check=False):
    with Machine("build/cons32-mcp", "build/kernel.c32n", str(image), "--graphics", "v2") as m:
        m.await_prompt("/>")
        m.line("run sc " + args)
        if args == "checks":
            m.await_line("sc clipped", 4)
            for x, y, want in [(0, 0, "112233"), (7, 0, "445566"), (0, 8, "778899"),
                               (512, 20, "112233"), (513, 20, "445566")]:
                got = m.tool("frame_read", x=x, y=y, w=1, h=1)["rows"][0]
                if got.lower() != want:
                    raise RuntimeError(f"clipped at {x},{y}: {got} expected {want}")
            m.key("x")
        if check:
            for phase, moving in enumerate((0, 1, 16)):
                prefix = f"sc row {moving} "
                m.await_state(prefix, lambda rows: any(r.startswith(prefix) for r in rows), 4)
                compare(m, width, height, phase)
                m.key("x")
        m.await_line("sc result 0", 18)
        rows = m.console()
        v2 = m.tool("video_inspect")["v2"]
        if v2["commit_refusals"] or v2["upload_refusals"]:
            raise RuntimeError(v2)
        return rows


def measure(image, width, height, path, check):
    mode = "check" if check else "bench"
    rows = run(image, f"{width} {path} {mode}", width, height, check)
    setup, = [int(r.split()[2]) for r in rows if r.startswith("sc setup ")]
    samples = [list(map(int, r.split()[2:])) for r in rows if r.startswith("sc row ")]
    if [r[0] for r in samples] != [0, 1, 16]:
        raise RuntimeError(rows)
    costs = []
    for moving, frames, mean, peak, cost, blanks in samples:
        # STARTED can lead publication by one additional frame at either endpoint.
        if frames != (4 if check else 120) or not 0 < mean <= peak or not cost or abs(blanks - frames) > 1:
            raise RuntimeError(rows)
        print(f"{width:4}x{height} {path:5} {setup:8} {moving:6} {mean:8} {peak:8} "
              f"{cost:8} {frames:6} {blanks:6}", flush=True)
        costs.append(cost)
    return costs, samples[-1][2]


def main(directory, check):
    image = directory / "system.img"
    shutil.copyfile("build/system-v2.img", image)
    disk = ["build/cons32-disk", str(image)]
    installed = directory / "installed.o"
    subprocess.run(disk + ["get", "/SYS/LIB/LIBSCENE.O", str(installed)], check=True)
    if installed.read_bytes() != Path("build/libscene.o").read_bytes():
        raise RuntimeError("LIBSCENE.O differs from build")
    subprocess.run(disk + ["put", "build/scene-bench", "/BIN/SC"], check=True)
    if check:
        for case in ("patch", "space", "checks"):
            run(image, case)
    print("raster   path     setup moving cpu-mean cpu-peak   device frames blanks")
    for width, height in ((640, 480), (1024, 768)):
        moving = {}
        raw, moving["raw"] = measure(image, width, height, "raw", check)
        for path in ("scene", "bulk", "emit"):
            costs, moving[path] = measure(image, width, height, path, check)
            if raw != costs:
                raise RuntimeError(f"{path} device cost differs at {width}: {raw} vs {costs}")
        if moving["bulk"] >= moving["scene"]:
            raise RuntimeError(f"bulk moves did not reduce 16-sprite submission time: {moving}")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        main(Path(tmp), sys.argv[1] == "test-libscene")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
