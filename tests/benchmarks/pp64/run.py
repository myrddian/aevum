# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Compare compact guest publication rates and full indexed rasters across revisions."""

from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path

from lisp_demos import Machine


def progress(machine):
    video = machine.tool("video_inspect")
    v2 = video["v2"]
    if v2["commit_refusals"] or v2["upload_refusals"] or v2["list_error"]:
        raise RuntimeError(v2)
    return video["frame"], v2["frame_published"]


def raster(machine):
    digest = sha256()
    for y in range(0, 480, 64):
        height = min(480 - y, 64)
        rows = [bytearray() for _ in range(height)]
        for x in range(0, 640, 64):
            area = machine.tool("frame_read", layer="raster", x=x, y=y, w=64, h=height)
            for row, fragment in zip(rows, area["rows"], strict=True):
                row.extend(bytes.fromhex(fragment))
        for row in rows:
            assert len(row) == 640
            digest.update(row)
    return digest.hexdigest()


def benchmark(program, guest):
    with Machine("build/cons32-mcp", guest / "kernel.c32n", guest / "shell.img",
                 "--graphics", "v2", "--disk-volatile") as m:
        m.await_prompt("/>")
        m.line("run " + program)
        # Sample more frequently than vblank to compare the same published frames.
        start = None
        for _ in range(1000):
            m.step(200_000)
            frame, published = progress(m)
            if start is None and published == 5:
                start = frame
                print(program, "image 5", raster(m), flush=True)
            if start is not None and published == 65:
                print(program, "60 publications in", frame - start, "refreshes")
                print(program, "image 65", raster(m), flush=True)
                return
        raise RuntimeError((program, progress(m), m.console()))


parser = ArgumentParser(description=__doc__)
parser.add_argument("--guest-build", type=Path, default=Path("build"),
                    help="reuse a fixed guest kernel and shell image on both simulators")
args = parser.parse_args()
for name in ("railball", "lutlight"):
    benchmark(name, args.guest_build)
