#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare matched intervals in two full compact board runs."""
from pathlib import Path
import re
import sys


def read_run(path, gui):
    lines = path.read_text().splitlines()
    records = {}
    events = []
    frames = 0
    for line in lines:
        if "Fatal" in line or "%Error" in line:
            raise ValueError(f"{path}: {line}")
        match = re.match(r"(FB|DRAG|END)\s*(\d*)\s+t=\s*(\d+) n=\s*(\d+) idle=\s*(\d+)", line)
        if match is None:
            continue
        kind, seq, clocks, native, idle = match.groups()
        if kind == "FB":
            frames += 1
            if frames != int(seq):
                raise ValueError(f"{path}: missing framebuffer update")
        if kind == "DRAG":
            events.append((int(clocks), line.split("event=")[1]))
        records[kind + seq] = int(clocks), int(native), int(idle), frames
    if "END" not in records:
        raise ValueError(f"{path}: missing completion")
    if gui:
        if len(events) != 13 or any(t - events[0][0] != i * 1000000 for i, (t, _) in enumerate(events)):
            raise ValueError(f"{path}: incomplete input")
        start, end = records["DRAG0"], records["END"]
    else:
        start, end = records["FB2"], records["FB14"]
    t, n, idle, flips = (b - a for a, b in zip(start, end))
    if flips <= 0 or n <= 0 or not 0 <= idle < t:
        raise ValueError(f"{path}: invalid counters")
    return n, t, idle, flips, n / t, n / (t - idle), events


def compare(directory):
    print("job build native clocks irq_sleep flips ipc active_ipc")
    for name in ("gui", "AFTERGLOW", "COPBLIT2", "RAILBALL"):
        inputs = []
        for version in (74, 75):
            data = read_run(directory / f"{name}{version}.log", name == "gui")
            inputs.append([value for _, value in data[-1]])
            print(name, version, *data[:4], f"{data[4]:.6f}", f"{data[5]:.6f}")
        if inputs[0] != inputs[1]:
            raise ValueError("Mismatched drag input")


if __name__ == "__main__":
    compare(Path(sys.argv[1]))
