#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
"""Subtract the short control and compare identical guest work on builds 74 and 75."""
from pathlib import Path
import re
import sys

JOBS = ("walk", "bitmap", "reloc", "add", "compare", "mul", "div", "mix", "move")


def samples(path):
    records = {}
    key = None
    for line in path.read_text().splitlines():
        if line.startswith("WORKLOAD "):
            _, job, count = line.split()
            key = (job, int(count))
            records[key] = {}
        elif line.startswith("CACHE "):
            # BUS counts physical CPU requests. Compare guest stores by adding
            # local stores and excluding victim writes already counted once.
            stats = {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", line)}
            records[key]["wr"] += stats["stores"] - stats["evictions"]
            records[key]["bytes"] += stats["store_bytes"] - 4 * stats["evictions"]
        elif line.startswith("PIN "):
            values = dict(re.findall(r"(\w+)=(\d+)", line))
            records[key].update({f"pin_{k}": int(v) for k, v in values.items()})
        elif line.startswith(("RUN ", "PIPE ", "BUS ", "WAIT ", "HALT ")):
            values = dict(re.findall(r"(\w+)=(\w+)", line))
            records[key].update({k: int(v, 16 if k in ("pc", "tos") else 10) for k, v in values.items()})
    result = {}
    for job in JOBS:
        small, big = records[job, 20], records[job, 220]
        if any("tos" not in row or row["idle"] or row["dma"] for row in (small, big)):
            raise ValueError(f"{job}: incomplete run, sleep or DMA interference")
        work = {k: big[k] - small[k] for k in big}
        if work["io"] or work["mmio"] or work["t"] <= 0:
            raise ValueError(f"{job}: peripheral access or invalid interval")
        result[job] = work
    return records, result


def opcodes(path):
    # Each row describes the instructions between two HALTs less the
    # matching short run. Microinstruction retirements include completion
    # of explicit memory operations. Data waits exclude that final edge.
    rows = {}
    sign = 0
    for line in path.read_text().splitlines():
        if line.startswith("WORKLOAD "):
            _, job, count = line.split()
            if job not in JOBS[:3]:
                break
            sign = 1 if count == "220" else -1
        if line.startswith("OP "):
            row = rows.setdefault(line.split()[1], [0, 0, 0, 0])
            for i, value in enumerate(re.findall(r"=(\d+)", line)):
                row[i] += sign * int(value)
    if rows:
        print("C op count micro data fast")
        for op, row in sorted(rows.items(), key=lambda item: -sum(item[1][1:])):
            if any(row):
                print(op, *row)


def bandwidth(rows):
    if not all("pin_read" in row for row in rows.values()):
        return
    print("job local_reads csc_reads sdram_read_bytes sdram_write_bytes MB/s raw_peak_pct")
    for name in (*JOBS, "C"):
        group = JOBS[:3] if name == "C" else [name]
        ticks = sum(rows[job]["t"] for job in group)
        reads = sum(rows[job]["pin_read"] for job in group)
        writes = sum(rows[job]["pin_write"] for job in group)
        local = sum(rows[job].get("local_reads", 0) for job in group)
        csc = sum(rows[job]["dr"] for job in group)
        rate = (reads + writes) * 32 / ticks
        print(name, local, csc, reads, writes, f"{rate:.3f}", f"{100 * rate / 192:.2f}")


def compare(directory):
    r74, baseline = samples(directory / "fixed74.log")
    r75, candidate = samples(directory / "fixed75.log")
    for key, old in r74.items():
        new = r75[key]
        if old["dr"] + old.get("local_reads", 0) != new["dr"] + new.get("local_reads", 0):
            raise ValueError(f"{key}: mismatch in total RAM reads")
        for field in ("tos", "native", "pc", "wr", "bytes"):
            if r75[key][field] != old[field]:
                raise ValueError(f"{key}: mismatch in {field}")
    print("job native t74 t75 ipc74 ipc75 speedup fetch74 fetch75 data74 data75 compute74 compute75 blocked75")
    for job in JOBS:
        a, b = baseline[job], candidate[job]
        n, t, u = a["native"], a["t"], b["t"]
        print(job, n, t, u, f"{n/t:.4f}", f"{n/u:.4f}", f"{t/u:.4f}",
              a["fetchwait"], b["fetchwait"], a["datawait"], b["datawait"],
              a["compute"], b["compute"], b["blocked"])
    bandwidth(candidate)
    a, b = baseline["move"], candidate["move"]
    if a["bytes"] != 12288 or b["bytes"] != 12288:
        raise ValueError("MOVEW payload differs")
    print("MOVEW MB/s at 32 MHz", *(round(w["bytes"] * 32 / w["t"], 3) for w in (a, b)))


if __name__ == "__main__":
    compare(Path(sys.argv[1]))
    opcodes(Path(sys.argv[1]) / "fixed75.log")
