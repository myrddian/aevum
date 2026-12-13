# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a
# particular purpose. See LICENSE for the terms governing use, modification, and redistribution.

"""Compare a fixed PP issue stream under different return and TRAM port schedules."""

import csv
import json
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

CASES = ("scene", "small", "minimum", "affine", "tunnel", "tunnel-min", "soccer", "copblit", "text")
LAYOUTS = ("split", "dual", "wide")
POLICIES = ("blocking", "early", "fast", "slow", "gapped", "variable", "registered")
CLOCKS = ("issued", "reads", "latency", "dependency", "blocked", "drain")
FIELDS = CLOCKS + ("clocks", "overlap", "stages", "setup", "input", "map", "barriers", "frames", "peak")


def reference(root, case):
    frames = {}
    with (root / (case + ".jsonl")).open() as stream:
        for p in map(json.loads, stream):
            ops = [e["work"] for e in p["events"] if e["op"] in ("DRAW", "DRAWD", "LOAD")]
            fills = sum(w["vram"] - w["load"] for w in ops)
            if p["frame"] in frames or p["captured"] != p["kept"]:
                raise ValueError(f"{case} has a duplicate frame or a truncated profile")
            frames[p["frame"]] = p["total"]["issued"], len(ops), fills
    if not frames or len(frames) != p["captured"]:
        raise ValueError(f"{case} incomplete profile")
    return frames


def replay(root, case, results):
    frames = reference(root, case)
    csv_path = root / (case + ".csv")
    with csv_path.open("w") as out:
        subprocess.run(["build/cons32-bankbench", root / (case + ".rfl")], stdout=out, check=True)
    missing = {(frame, policy, layout) for frame in frames for policy in POLICIES for layout in LAYOUTS}
    with csv_path.open() as stream:
        for row in csv.DictReader(stream):
            layout, policy = row.pop("layout"), row.pop("policy")
            frame = int(row.pop("frame"))
            values = {k: int(v) for k, v in row.items()}
            missing.remove((frame, policy, layout))
            fills = sum(values[k] for k in ("setup", "input", "map"))
            observed = values["issued"], values["barriers"], fills * 128
            if observed != frames[frame] or sum(values[k] for k in CLOCKS) != values["clocks"]:
                raise ValueError(f"{case} frame {frame} mismatched profile or clock accounting")
            for label in (case, "pooled"):
                totals = results[label, policy, layout]
                totals.update(values)
                totals["frames"] += values["issued"] != 0
                totals["peak"] = max(totals["peak"], values["clocks"])
    if missing:
        raise ValueError(f"{case} missing {len(missing)} replay rows")


def report(root, results):
    with (root / "summary.csv").open("w") as out:
        writer = csv.writer(out)
        writer.writerow(("case", "policy", "layout", *FIELDS))
        for key, totals in results.items():
            writer.writerow((*key, *(totals[k] for k in FIELDS)))
    print("One PP, serial issue. Columns are clocks for all starts, excluding the rest of the frame.")
    print("case         policy           split          dual          wide    dual/split    wide/split")
    for case in (*CASES, "pooled"):
        for policy in POLICIES:
            if case not in ("pooled", "tunnel-min") and policy != "early":
                continue
            a, b, c = [results[case, policy, name]["clocks"] for name in LAYOUTS]
            line = f"{case:12} {policy:11} {a:12,}  {b:12,}  {c:12,}"
            print(line + (f"  {b/a-1:+11.3%}   {c/a-1:+11.3%}" if a else "   no PP work"))
    print(f"Per-frame clocks, fill waits and read/write overlap in {root}/*.csv")


def main(root):
    results = defaultdict(Counter)
    for case in CASES:
        replay(root, case, results)
    report(root, results)


if __name__ == "__main__":
    main(Path(sys.argv[1]))

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
