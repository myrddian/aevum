# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a
# particular purpose. See LICENSE for the terms governing use, modification, and redistribution.

"""Replay one PP with different numbers of independent groups in flight."""

import csv
import json
import struct
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

CASES = ("scene", "small", "minimum", "affine", "tunnel", "tunnel-min", "soccer", "copblit", "text")
POLICIES = ("early", "registered", "variable")
MODES = ("one", "ordered3", "two", "three", "four", "eight")
SHARED = ("issued", "stages", "reads", "barriers")
SERIAL = ("clocks", "dependency", "drain", "overlap")


def write_plan(root, case):
    # GRP1 uses native u32s like RFL1. Store only the boundaries absent
    # from RFL1. Address lists and fill decisions stay in the original trace.
    words = [0x47525001]
    groups = {}
    with (root / (case + ".jsonl")).open() as stream:
        for frame in map(json.loads, stream):
            number = frame["frame"]
            if number in groups or frame["captured"] != frame["kept"]:
                raise ValueError(f"{case} duplicate or truncated profile")
            groups[number] = frame["total"]["groups"]
            ops = [e["work"] for e in frame["events"] if e["op"] in ("LOAD", "DRAW", "DRAWD")]
            words.extend((number, len(ops)))
            for op in ops:
                count = op["groups"]
                length, remainder = divmod(op["issued"], max(1, count))
                if remainder or bool(count) != bool(length) or length > 16:
                    raise ValueError(f"{case} invalid group length in frame {number}")
                words.extend((count, length, int(op["rowtab"] > 0)))
    if not groups or len(groups) != frame["captured"]:
        raise ValueError(f"{case} missing frames")
    (root / (case + ".grp")).write_bytes(struct.pack(f"={len(words)}I", *words))
    return groups


def compare(values, base, groups, mode):
    fields = SHARED + SERIAL if mode == "one" else SHARED
    fills = sum(int(base[key]) for key in ("setup", "input", "map"))
    return (values["groups"] == groups and values["fills"] == fills
            and values["clocks"] >= values["issued"]
            and all(values[key] == int(base[key]) for key in fields))


def replay(root, case, results):
    groups = write_plan(root, case)
    with (root / (case + ".csv")).open() as stream:
        base = {(int(r["frame"]), r["policy"]): r for r in csv.DictReader(stream)
                if r["layout"] == "split"}
    missing = {(f, p, m) for f in groups for p in POLICIES for m in MODES}
    output = root / (case + ".groups.csv")
    with output.open("w") as out:
        subprocess.run(["build/cons32-bankbench", "--groups", root / (case + ".rfl"),
                        root / (case + ".grp")], stdout=out, check=True)
    with output.open() as stream:
        for row in csv.DictReader(stream):
            frame, policy, mode = int(row.pop("frame")), row.pop("policy"), row.pop("mode")
            missing.remove((frame, policy, mode))
            values = {k: int(v) for k, v in row.items()}
            if not compare(values, base[frame, policy], groups[frame], mode):
                raise ValueError(f"{case} frame {frame} {policy} {mode} disagrees with refill replay")
            for label in (case, "pooled"):
                results[label, policy, mode].update(values)
    if missing:
        raise ValueError(f"{case} missing {len(missing)} replay rows")


def report(root, results):
    fields = list(results["pooled", "registered", "one"])
    with (root / "groups-summary.csv").open("w") as out:
        writer = csv.writer(out)
        writer.writerow(("case", "policy", "mode", *fields))
        for key, totals in results.items():
            writer.writerow((*key, *(totals[k] for k in fields)))
    print("One PP, split TRAM. Clocks across starts. ordered3 keeps group-major word order.")
    print("case         policy     " + "".join(f"{m:>13}" for m in MODES) + "  one/three")
    for case in (*CASES, "pooled"):
        for policy in POLICIES:
            if policy != "registered" and case != "pooled":
                continue
            clocks = [results[case, policy, mode]["clocks"] for mode in MODES]
            rate = f"{clocks[0] / clocks[3]:.3f}x" if clocks[3] else "no PP work"
            print(f"{case:12} {policy:10}" + "".join(f"{n:13,}" for n in clocks) + f"  {rate}")
    print(f"Per-frame results in {root}/*.groups.csv and totals in {root}/groups-summary.csv")


def main(root):
    results = defaultdict(Counter)
    for case in CASES:
        replay(root, case, results)
    report(root, results)


if __name__ == "__main__":
    main(Path(sys.argv[1]))

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
