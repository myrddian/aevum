# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a
# particular purpose. See LICENSE for the terms governing use, modification, and redistribution.

"""Pair the offline demand replay with Phase 1 frame costs. No performance gates."""

from collections import Counter, defaultdict
import csv
import json
from pathlib import Path
import subprocess
import sys


WORKLOADS = ("scene", "small", "minimum", "copblit", "text", "affine", "tunnel", "tunnel-min", "soccer")
LINES = (32, 64, 128, 256)
POLICIES = ("direct", "two", "prefetch", "outside")
SETUP = (0, 8, 32)


def read_replay(root, name):
    path = root / f"{name}.csv"
    with path.open("w") as out:
        subprocess.run(["build/cons32-trambench", root / f"{name}.tram"], stdout=out, check=True)
    by_frame = defaultdict(dict)
    with path.open() as stream:
        for record in csv.DictReader(stream):
            r = {k: int(v) for k, v in record.items()}
            policy = POLICIES[0 if r["ways"] == 1 else 1 + r["hints"]]
            key = (r["line"], policy, r["space"])
            frame = by_frame[r["frame"]]
            if key in frame:
                raise ValueError(f"{name}: duplicate replay row {key}")
            frame[key] = r
    return by_frame


def paired_frames(root, name):
    replay = read_replay(root, name)
    with (root / f"{name}.jsonl").open() as stream:
        for line in stream:
            frame = json.loads(line)
            rows = replay.pop(frame["frame"])
            if len(rows) != len(LINES) * len(POLICIES) * 2:
                raise ValueError(f"{name}: incomplete sweep")
            yield frame, rows
    if replay:
        raise ValueError(f"{name}: incomplete profile, reduce capture interval")


def bursts(work, line):
    """Count aligned bursts for an equally priced explicit copy. Merge contiguous rows."""
    width, rows = work["width"], work["rows"]
    if work["stride"] == width:
        width, rows = width * rows, 1
    return sum(((work["base"] + y * work["stride"]) % line + width + line - 1) // line
               for y in range(rows))


def compare(frame, rows):
    t = frame["total"]
    loads = [e["work"] for e in frame["events"] if e["op"] == "LOAD"]
    # Remove the live simulator's fill cost before pricing a replacement cache.
    traffic = sum(e["work"]["vram"] for e in frame["events"]
                  if e["op"] in ("DRAW", "DRAWD", "LOAD")) - t["load"]
    explicit = sum(w["edges"] for w in loads if w["load"])
    hints = sum(1 for w in loads if not w["load"])
    other = frame["cost"] - explicit - hints - (traffic // 128) * 24
    other += (t["vram"] - t["load"] + 7) // 8 - (t["vram"] + 7) // 8
    for line in LINES:
        copies = sum(bursts(w, line) for w in loads)
        for policy in POLICIES:
            a, b = (rows[line, policy, i] for i in (0, 1))
            if (a["loaded"] + b["loaded"] != t["load"] or
                    a["samples"] != t["input"] + t["rowtab"] or b["samples"] != t["map_bytes"]):
                raise ValueError(f"Trace and profile disagree at frame {frame['frame']}")
            misses = a["misses"] + b["misses"]
            fills = misses + a["prefetched"] + b["prefetched"]
            row = Counter(original=frame["cost"], load=t["load"], other=other,
                          live_fill_B=traffic, hints=hints,
                          probes=a["probes"] + b["probes"], misses=misses,
                          fills=fills, traffic=fills * line, frames=1)
            for setup in SETUP:
                charge = setup + line // 8
                row[f"explicit{setup}"] = other + copies * charge
                row[f"cache{setup}"] = other + fills * charge
            yield (line, policy), row


def checkpoints(root, name):
    if name not in ("scene", "small", "minimum"):
        return {}
    with (root / f"{name}.checkpoints").open() as stream:
        return {int(parts[3]): parts[1] for parts in map(str.split, stream) if parts and parts[0] == "checkpoint"}


def hit(row):
    if not row["probes"]:
        return "-"
    value = f"{1 - row['misses'] / row['probes']:.4%}"
    return ">99.9999%" if row["misses"] and value == "100.0000%" else value


def print_sweep(label, table):
    print(f"\n{label}")
    print("line policy    demand_hit    misses   fill_B      C_v2 explicit8    cache0    cache8   cache32")
    for (line, policy), r in table.items():
        print(f"{line:4} {policy:9} {hit(r):>10} {r['misses']:9} {r['traffic']:8}"
              f" {r['original']:9} {r['explicit8']:9} {r['cache0']:9} {r['cache8']:9} {r['cache32']:9}")


def compare_live(scenes, ways):
    oracle, minimum = (scenes[name] for name in ("small", "minimum"))
    a, b = (sum(r["original"] for r in frames.values()) for frames in (oracle, minimum))
    print(f"\nLive managed TRAM, 128 B {ways}-way, all walks including setup")
    print("machine   walks    edges  demand-only replay  fill_B   hints")
    for name, frames in scenes.items():
        total = sum(frames.values(), Counter())
        print(f"{name:8} {len(frames):6} {total['original']:8} {total['cache8']:19}"
              f" {total['live_fill_B']:7} {total['hints']:7}")
    gaps = [(r["original"] / oracle[k]["original"] - 1, k) for k, r in minimum.items() if k.isdigit()]
    worst, label = max(gaps)
    print(f"Minimum vs oracle {b / a - 1:+.3%} overall, worst checkpoint {label} {worst:+.3%}")


def main(root):
    totals = defaultdict(Counter)
    by_case = {}
    ways = None
    scenes = {"small": {}, "minimum": {}}
    with (root / "comparison.csv").open("w") as stream:
        writer = None
        for name in WORKLOADS:
            labels = checkpoints(root, name)
            workload = defaultdict(Counter)
            for frame, rows in paired_frames(root, name):
                current = frame.get("tram_ways", 1)
                if current not in (1, 2) or ways not in (None, current):
                    raise ValueError("Inconsistent live cache configuration")
                ways = current
                label = labels.get(frame["frame"], "")
                for (line, policy), row in compare(frame, rows):
                    if writer is None:
                        writer = csv.writer(stream)
                        writer.writerow(["case", "frame", "checkpoint", "line", "policy", *row])
                    writer.writerow([name, frame["frame"], label, line, policy, *row.values()])
                    if name in scenes and (line, policy) == (128, POLICIES[ways - 1]):
                        scenes[name][label or f"setup{frame['frame']}"] = row
                    if name == "minimum" and label == "13":
                        by_case[line, policy] = row
                    workload[line, policy].update(row)
            print_sweep(name + " (all captured frames)", workload)
            for key, row in workload.items():
                totals[key].update(row)
    print_sweep("Combined trace (unequal workload lengths)", totals)
    print_sweep("Minimum checkpoint 13", by_case)
    compare_live(scenes, ways)
    print(f"Raw input/map counters and per-frame comparison in {root}/*.csv")


if __name__ == "__main__":
    main(Path(sys.argv[1]))

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
