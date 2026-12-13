#!/usr/bin/env python3
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Summarise the monitor and gfxdiff JSONL traces. No performance thresholds."""

import json
from pathlib import Path
import sys


def frames(root, name):
    with (root / (name + ".jsonl")).open() as stream:
        return [json.loads(line) for line in stream]


def checkpoints(root, name):
    by_frame = {p["frame"]: p for p in frames(root, name)}
    with (root / (name + ".checkpoints")).open() as stream:
        for line in stream:
            if line.startswith("checkpoint "):
                _, index, _, number = line.split()
                yield f"{name}/{index}", by_frame[int(number)]


def examples(root):
    for name in ("scene", "small", "minimum"):
        yield from checkpoints(root, name)
    for name, blanks in (("copblit", [240]), ("affine", [156]), ("tunnel", [156]), ("soccer", [400, 402])):
        trace = frames(root, name)
        for blank in blanks:
            # A refresh can contain zero or several starts. Use the most recent
            # recorded dispatch through this interval, labelled by its actual edge.
            sample = max((p for p in trace if p["blank"] <= blank), key=lambda p: p["start_edge"])
            yield f"{name}@{sample['start_edge']}", sample
    # First session. The fixture submits five frames per size, with three warmups.
    text = [p for p in frames(root, "text") if any(e["op"] == "EXPAND" for e in p["events"])]
    for i, glyphs in enumerate((1, 40, 128)):
        yield f"text/{glyphs}", text[i * 5 + 3]
        yield f"edit/{glyphs}", text[i * 5 + 4]


def ratio(n, d, scale=1):
    return f"{scale * n / d:.2f}" if d else "-"


def source_bytes(events):
    """Union of VRAM LOAD and hint source intervals, including duplicates across bands only once."""
    intervals = []
    for event in events:
        w = event["work"]
        if event["op"] == "LOAD":
            for y in range(w["rows"]):
                start = w["base"] + y * w["stride"]
                intervals.append((start, start + w["width"]))
    count = end = 0
    for start, stop in sorted(intervals):
        count += max(0, stop - max(end, start))
        end = max(end, stop)
    return count


def summary(label, p):
    t = p["total"]
    samples = t["input"] + t["map_bytes"] + t["rowtab"]
    two = p["two"]
    fills = sum(e["work"]["vram"] for e in p["events"]
                if e["op"] in ("DRAW", "DRAWD", "LOAD")) - t["load"]
    return (
        label, p["frame"], p["cost"], len(p["bands"] or []), t["draws"] - t["empty"],
        t["cycles"], t["idle"], ratio(t["cycles"], 4 * p["cost"], 100),
        ratio(t["pixels"], 4 * t["groups"], 100), ratio(t["fetch"], t["issued"], 100),
        ratio(t["alu"], t["issued"], 100), t["load"], fills, source_bytes(p["events"]),
        samples, ratio(samples, p["unique"]),
        ratio(samples, t["load"]), t["vram"], t["lines64"], t["input_extra"], t["map_extra"],
        p["one"]["edges"], two["edges"], two["hazard"], two["capacity"], two["drain"], two["parallel"],
    )


def compare_workers(root):
    count = commands = 0
    best = (0, "", 0, 0, 0)
    soccer = [0, 0]
    for name in ("scene", "small", "minimum", "copblit", "text", "affine", "tunnel", "tunnel-min", "soccer"):
        trace = frames(root, name)
        if trace[-1]["captured"] != len(trace):
            print(f"{name} retained {len(trace)} of {trace[-1]['captured']} frame starts")
        for p in trace:
            count += 1
            commands += p["commands"]
            one = p["one"]["edges"]
            two = p["two"]["edges"]
            best = max(best, ((one - two) / one, name, p["frame"], one, two))
            if name == "soccer" and 361 <= p["blank"] <= 480:
                soccer[0] += one
                soccer[1] += two
    fraction, name, frame, one, two = best
    print(f"{count} frames, {commands} commands. Largest estimated reduction with two whole-draw workers "
          f"{fraction:.3%} ({name} frame {frame}, {one} to {two} edges).")
    if soccer[0]:
        print(f"Soccer blanks 361-480, one vs two workers {soccer[0]} vs {soccer[1]} edges "
              f"({1 - soccer[1] / soccer[0]:.3%} reduction).")


def compare_tunnel(root):
    scenes = [[p for p in frames(root, name) if p["total"]["draws"]]
              for name in ("tunnel", "tunnel-min")]
    count = min(60, *map(len, scenes))
    if not count:
        print("Tunnel comparison unavailable, no matching draws")
        return
    oracle, minimum = [sum(p["cost"] for p in scene[:count]) / count for scene in scenes]
    print(f"Tunnel first {count} drawn frames, mean edges minimum {minimum:.1f}, "
          f"oracle {oracle:.1f} ({minimum / oracle - 1:+.2%}).")


def main(root):
    ways = frames(root, "minimum")[0].get("tram_ways", 1)
    print(f"Live managed TRAM, 128 B lines, {ways}-way. One and two below refer to DRAW workers.")
    header = ("case frame C bands draws busy idle busy% lanes% fetch% alu% LOAD fill_B requested_sources "
              "samples per_distinct "
              "per_LOAD VRAM lines64 extra_input extra_map one two hazard capacity drain parallel")
    rows = [header.split()] + [list(map(str, summary(label, p))) for label, p in examples(root)]
    widths = [max(map(len, column)) for column in zip(*rows)]
    for row in rows:
        print(" ".join(cell.rjust(width) for cell, width in zip(row, widths)))
    compare_workers(root)
    compare_tunnel(root)
    print(f"Per-frame, band and command reports in {root}/*.jsonl. One and two are host estimates.")


if __name__ == "__main__":
    main(Path(sys.argv[1]))

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
