# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Attribute guest edges between function entries in the unmodified scene benchmarks."""
from collections import Counter
from pathlib import Path
import re
import subprocess
import tempfile

from lisp_demos import Machine
from run import prepare_image

# Each marker starts a phase lasting until the next marker, including callees,
# returns and interrupts. Repeated intervals such as the two tile draws add up.
CORE = (
    "core_begin", "scene_render", "gc_ready", "gc_emit_state", "rectangle",
    "charge_sprites", "gc_reserve_sprites", "core_submit", "flush_list",
    "flush_surfaces", "flush_descriptors", "flush_batch",
    "g2_driver_patch_commit", "commit_start", "gc_retire",
)
BULK = (
    "scene_move_many", "scene_submit", "g2_raw_patch", "g2_driver_patch",
    "g2_raw_commit", "g2_driver_commit",
)
PREPARED = (
    "scene_set_positions", "core_submit_list", "gc_repeat", "g2_driver_patch_commit",
    "patch_runs", "commit_start", "gc_issue",
)
FRAMES = 120
MOVERS = (0, 1, 16)


def markers(binary, entry, names):
    symbols = subprocess.check_output(["build/ld-symbols", binary], text=True)
    offsets = {}
    for line in symbols.splitlines():
        fields = line.split()
        if len(fields) == 5 and fields[2] == "1":
            name = re.sub(r"^__S\d+_", "", fields[4])
            if name in names or name == "__cc_entry":
                if name in offsets:
                    raise RuntimeError(f"ambiguous marker {name} in {binary}")
                offsets[name] = int(fields[3], 16)
    base = entry - offsets["__cc_entry"]
    return {base + offsets[name]: name for name in names}


def stop(machine, points):
    result = machine.tool("run_until", clocks=10_000_000)
    if result["stop"] != "Breakpoint":
        raise RuntimeError((result["stop"], machine.console()))
    state = result["state"]
    return points[state["native"]["ir_address"]], state["clocks"]


def phase(machine, points):
    totals = Counter()
    for _ in range(FRAMES):
        # The warm-up submission before each phase has no TimeEdges pair.
        current, start = stop(machine, points)
        while current != "TimeEdges":
            current, start = stop(machine, points)
        while True:
            following, end = stop(machine, points)
            totals[current] += end - start
            if following == "TimeEdges":
                break
            current, start = following, end
    totals["total"] = sum(totals.values())
    return totals


def report(machine, width, path, names, samples):
    rows = [row.split() for row in machine.console() if row.startswith("sc row ")]
    if len(rows) != len(MOVERS):
        raise RuntimeError(rows)
    for moving, totals, row in zip(MOVERS, samples, rows):
        expected = [moving, FRAMES, totals["total"] // FRAMES]
        if list(map(int, row[2:5])) != expected:
            raise RuntimeError((row, expected))
    print(f"{width} {path} guest edges per frame       0          1         16 movers")
    for name in ("TimeEdges", *names, "total"):
        label = "edits and entry" if name == "TimeEdges" else name
        print(f"{label:27}", *(f"{s[name] / FRAMES:10.2f}" for s in samples), flush=True)


def profile(image, width, path, names):
    managed = path != "bulk"
    program, mode = ("sc2", "verify") if managed else ("sc", "bench")
    binary = "build/scene2-bench" if managed else "build/scene-bench"
    with Machine("build/cons32-mcp", "build/kernel.c32n", str(image), "--graphics", "emulator_2") as m:
        m.await_prompt("/>")
        lookup = m.request("tools/call", {"name": "symbol_lookup", "arguments": {"name": "TimeEdges"}})
        # An IRQ between shim dispatch and DI can skew a sample by a full
        # handler. Break immediately after DI in kernel/timing/clock.c.
        target = lookup["structuredContent"]["target"]
        code = m.tool("memory_read", address=target, count=6, width=1)["values"]
        if code[0] != 0x30 or code[2:] != [0x39, 7, 0x36, 0]:
            raise RuntimeError(f"expected ENTER, RDCTX 7, DI in TimeEdges, found {code}")
        clock = target + len(code)
        points = {clock: "TimeEdges"}
        m.line(f"run {program} {width} {path} {mode}")
        m.tool("breakpoint_set", address=clock)
        stop(m, points)  # Start and end of bench_open, outside the measured frames.
        stop(m, points)
        tasks = m.tool("task_list")["tasks"]
        entry, = [t["entry"] for t in tasks if t["name"] == program.upper()]
        for pc, name in markers(binary, entry, names).items():
            m.tool("breakpoint_set", address=pc)
            points[pc] = name
        samples = []
        for moving in MOVERS:
            samples.append(phase(m, points))
            if managed:
                prefix = f"sc row {moving} "
                m.await_state(prefix, lambda rows: any(r.startswith(prefix) for r in rows), 3)
                m.key("x")
        for pc in points:
            m.tool("breakpoint_clear", address=pc)
        m.await_line("sc result 0", 3)
        report(m, width, path, names, samples)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        image = prepare_image(Path(directory), True)
        for width in (640, 1024):
            profile(image, width, "bulk", BULK)
            profile(image, width, "core", CORE)
            profile(image, width, "list", PREPARED)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
