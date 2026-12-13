# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a
# particular purpose. See LICENSE for the terms governing use, modification, and redistribution.

"""Replay grouped PP reads, reconcile them with the profile, and report service demand."""

import csv
import json
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path


CASES = ("scene", "small", "minimum", "affine", "tunnel", "tunnel-min", "soccer", "copblit", "text")
KEY = ("space", "banks", "bytes", "xor", "ports")
SUM = ("samples", "active", "distinct", "words", "rounds", "conflicts", "above_two")
INPUT = ((4, 1, 0, 1), (4, 4, 0, 1), (4, 1, 6, 1), (4, 2, 7, 1), (4, 4, 7, 1),
         (4, 8, 7, 1), (8, 1, 6, 1), (16, 1, 6, 1), (4, 1, 7, 2), (16, 1, 6, 2))
MAP = ((1, 2, 0, 1), (2, 2, 7, 1), (4, 2, 6, 1), (2, 2, 0, 2))
PAIRS = {
    "control": ((4, 1, 0, 1), (1, 2, 0, 1)),
    "split": ((8, 1, 6, 1), (4, 2, 6, 1)),
    "dual": ((4, 1, 7, 2), (2, 2, 0, 2)),
    "wide-dual": ((16, 1, 6, 2), (2, 2, 0, 2)),
}


def reconcile(row, profile):
    # Check observations, never a threshold or a preferred layout.
    total = profile["total"]
    if any(row[k] != total[k] for k in ("tex", "tile", "spr")):
        raise ValueError("FETCH group counts disagree")
    if row["space"] == 1:
        if 2 * row["samples"] != total["map_bytes"] or row["distinct"] - row["active"] != total["map_extra"]:
            raise ValueError("Map requests disagree")
    elif row["samples"] != total["input"]:
        raise ValueError("Input byte counts disagree")
    elif tuple(row[k] for k in KEY[1:]) == (4, 1, 0, 1):
        if row["rounds"] - row["active"] != total["input_extra"]:
            raise ValueError("Control bank conflicts disagree")


def add(counts, row):
    for field in SUM:
        counts[field] += row[field]
    counts["worst"] = max(counts["worst"], row["worst"])


def replay(root, case, results):
    path = root / (case + ".csv")
    with path.open("w") as stream:
        subprocess.run(["build/cons32-bankbench", root / (case + ".bnk")], stdout=stream, check=True)
    with (root / (case + ".jsonl")).open() as stream:
        profiles = {p["frame"]: p for p in map(json.loads, stream)}
    if not profiles or len(profiles) != max(p["captured"] for p in profiles.values()):
        raise ValueError(f"{case} has an incomplete profile")
    seen = defaultdict(set)
    with path.open() as stream:
        for fields in csv.DictReader(stream):
            row = {k: int(v) for k, v in fields.items()}
            frame = row["frame"]
            key = tuple(row[k] for k in KEY)
            if frame not in profiles or key in seen[frame]:
                raise ValueError(f"{case} unexpected frame or layout at frame {frame}")
            seen[frame].add(key)
            reconcile(row, profiles[frame])
            for label in (case, "pooled"):
                add(results[label][key], row)
    if seen.keys() != profiles.keys() or any(keys != next(iter(seen.values())) for keys in seen.values()):
        raise ValueError(f"{case} missing frames or layouts")
    active = sum(p["total"]["input"] > 0 for p in profiles.values())
    print(f"{case:12} {len(profiles):4} frames, {active:4} with input reads")
    issued = sum(p["total"]["issued"] for p in profiles.values())
    fills = sum(e["work"]["vram"] - e["work"]["load"] for p in profiles.values()
                for e in p["events"] if e["op"] in ("DRAW", "DRAWD", "LOAD"))
    return Counter(issued=issued, fill_bytes=fills)


def save(root, results):
    with (root / "summary.csv").open("w") as stream:
        writer = csv.writer(stream)
        writer.writerow(("case", *KEY, *SUM, "worst", "read_bits", "read_bytes", "rounds_per_active"))
        for case, layouts in results.items():
            for key, row in layouts.items():
                _, banks, width, _, ports = key
                rate = row["rounds"] / row["active"] if row["active"] else ""
                writer.writerow((case, *key, *(row[k] for k in SUM), row["worst"],
                                 8 * banks * width * ports, width * row["words"], rate))


def show(results, space, layouts):
    name = "map" if space else "input"
    print(f"\n{name} service rounds per active group-word, pooled by request count")
    labels = ["pooled"] + [c for c in CASES if results[c][(space, *layouts[0])]["active"]]
    print("banks x bits XOR ports" + "".join(f"{label:>12}" for label in labels) + "    >1 (%)   >2 (%)")
    for banks, width, skew, ports in layouts:
        key = (space, banks, width, skew, ports)
        line = f"{banks:5} x {width*8:4} {skew:3} {ports:5} "
        for case in labels:
            r = results[case][key]
            line += f"{r['rounds'] / r['active']:12.6f}"
        r = results["pooled"][key]
        print(line + f"{r['conflicts']/r['active']:10.3%}{r['above_two']/r['active']:9.3%}")


def compare_pairs(root, results, work):
    print("\nInput + map rounds. Serial sensitivity adds one ALU round per issued group-word.")
    print("case             issued   fill bytes      control        split         dual    wide-dual")
    with (root / "pairs.csv").open("w") as stream:
        writer = csv.writer(stream)
        writer.writerow(("case", "layout", "issued", "fill_bytes", "read_rounds", "serial_rounds"))
        for case in (*CASES, "pooled"):
            issued, fills = work[case]["issued"], work[case]["fill_bytes"]
            line = f"{case:12}{issued:11,}{fills:13,}"
            for label, (source, maps) in PAIRS.items():
                reads = results[case][(0, *source)]["rounds"] + results[case][(1, *maps)]["rounds"]
                writer.writerow((case, label, issued, fills, reads, reads + issued))
                line += f"{reads:13,}"
            print(line)


def main(root):
    results = defaultdict(lambda: defaultdict(Counter))
    work = {case: replay(root, case, results) for case in CASES}
    work["pooled"] = sum(work.values(), Counter())
    save(root, results)
    show(results, 0, INPUT)
    show(results, 1, MAP)
    compare_pairs(root, results, work)
    print(f"Per-frame files and complete layout sweep in {root}. No DDR timing or fitted clock assumed.")


if __name__ == "__main__":
    main(Path(sys.argv[1]))

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
