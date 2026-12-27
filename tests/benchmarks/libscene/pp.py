# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Capture the compiled 1024-wide scene and account for its V2 frame cost."""
from collections import Counter
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

BUDGET = 16_000_000 / 60
TRACE = Path("build/scene2-pp.jsonl")


def capture(directory):
    disk = directory / "session.img"
    shutil.copyfile("build/system-v2.img", disk)
    cfg = directory / "boot.cfg"
    cfg.write_text("SESSION=/BIN/SC2\n")
    for op, source, dest in (("put", "build/cost/scene2-bench", "/BIN/SC2"),
                             ("write", cfg, "/SYS/BOOT.CFG")):
        subprocess.run(["build/aevum-disk", disk, op, source, dest], check=True)
    result = subprocess.run(["build/aevum-monitor", "--native", "build/kernel.c32n",
                             "--graphics", "emulator_2", "--disk", disk, "--disk-volatile",
                             "--vblanks", "180", "--gfx-profile", TRACE],
                            check=True, text=True, stdout=subprocess.PIPE)
    if "commit_refusals=0 upload_refusals=0" not in result.stdout:
        raise RuntimeError(result.stdout)


def account(frame):
    total = frame["total"]
    if total["store"] != 1024 * 768 or total["load"] or total["draws"] != 24 * 18:
        raise RuntimeError(f"unexpected scene at frame {frame['frame']}")
    charges = Counter(setup=64 + 4096, vram=(total["vram"] + 7) // 8)
    split_saving = 0
    for event in frame["events"]:
        work = event["work"]
        op = event["op"]
        if op == "DRAW" and work["tile"]:
            # Sensitivity only. Double SIMD throughput within each tile draw.
            # Leave its row and setup costs, sprites and all VRAM charges intact.
            cycles = work["cycles"]
            split_saving += (cycles + 3) // 4 - (cycles + 7) // 8
            key = "tiles"
        elif op == "DRAWD":
            key = "sprites"
        elif op == "ENDB":
            key = "store"
        else:
            key = "state"
        charges[key] += work["edges"]
    if sum(charges.values()) != frame["cost"]:
        raise RuntimeError((charges, frame["cost"]))
    charges.update(cost=frame["cost"], cycles=total["cycles"], empty=total["empty"],
                   map_extra=total["map_extra"], one=frame["one"]["edges"],
                   two=frame["two"]["edges"], parallel=frame["two"]["parallel"],
                   split=frame["cost"] - split_saving)
    return charges


def report():
    with TRACE.open() as src:
        frames = [json.loads(line) for line in src]
    scenes = [f for f in frames if len(f["bands"] or []) == 24]
    if len(scenes) != 33 or frames[-1]["captured"] != len(frames):
        raise RuntimeError(f"expected warm-up and 32 complete frames, got {len(scenes)}")
    rows = [account(f) for f in scenes[1:]]
    print("1024x768 compiled scene, 16 movers, 32 frames. Edges unless labelled.")
    print("                        mean      minimum      maximum")
    for key in ("cost", "tiles", "sprites", "store", "state", "setup", "vram",
                "cycles", "empty", "map_extra", "one", "two", "parallel", "split"):
        values = [row[key] for row in rows]
        print(f"{key:15} {sum(values)/len(rows):12.2f} {min(values):12} {max(values):12}")
    print(f"Minimum 60 Hz margin {BUDGET - max(r['cost'] for r in rows):.2f} edges")
    print("one/two/parallel are whole-draw scheduling estimates. split assumes double tile throughput.")
    print(f"Trace saved to {TRACE}")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        capture(Path(tmp))
        report()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
