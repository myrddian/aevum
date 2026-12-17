#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read cumulative counters at two displayed buffer changes in the compact test."""
from pathlib import Path
import re
import sys

from ipc import read_run


def snapshots(path):
    current, by_flip = {}, {}
    for line in path.read_text().splitlines():
        kind = line.split(maxsplit=1)[:1]
        if not kind:
            continue
        if kind[0] == "PICTURE":
            current["picture"] = dict(re.findall(r"(\w+)=(\w+)", line))
        if kind[0] in ("RAM", "PCM", "GUS", "DATA", "DETAIL"):
            current[kind[0]] = {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", line)}
        if kind[0] == "FB":
            f = int(line.split()[1])
            if any(current.get(k, {}).get("f") != f for k in ("RAM", "PCM", "GUS")):
                raise ValueError(f"missing counters for flip {f}")
            current["CPU"] = {k: int(v) for k, v in re.findall(r"(t|n|idle)=\s*(\d+)", line)}
            by_flip[f] = current
            current = {}
    return by_flip


def interval(frames, first, last=14):
    start, end = frames[first], frames[last]
    flips = last - first

    def delta(kind):
        return {key: value - start[kind][key] for key, value in end[kind].items()}

    cpu = delta("CPU")
    native, ticks, asleep = cpu["n"], cpu["t"], cpu["idle"]
    ipc, active = native/ticks, native/(ticks-asleep)
    ram, pcm, audio = (delta(k) for k in ("RAM", "PCM", "GUS"))
    if ticks != ram["t"] or abs(ram["mem"] - 3 * ticks) > 1:
        raise ValueError("inconsistent CPU and SDRAM clock windows")
    if not pcm["reads"] or not audio["feeds"] or not audio["changes"]:
        raise ValueError("no active PCM playback in this window")
    if audio["miss"] or abs(audio["samples"] - audio["scans"]) > 1:
        raise ValueError("audio scan did not keep up")
    if abs(audio["samples"] - ticks * 441 / 320000) > 1:
        raise ValueError("wrong sample count")
    # Word transfers for the PCM port, aligned line reads and scalar
    # writes for this demo. Count physical pin commands independently.
    print(f"{flips} displayed buffer intervals, {ticks} clocks, {ticks / 32000:.3f} ms")
    print(f"CPU native={native} IPC={ipc:.5f} active={active:.5f} sleep={asleep}")
    print(f"CPU local reads={audio['hit']} bus issues={audio['issue']} data waits={audio['wait']}")
    if "DATA" in start:
        d = delta("DATA")
        if sum(d[k] for k in ("issue", "ifetch", "read", "write", "io")) != audio["wait"]:
            raise ValueError("inconsistent data waits")
        print(f"CPU local stores={d['stores']} dirty evictions={d['victims']} "
              f"fetch waits={delta('DETAIL')['fetch']} operand waits={d['compute']}")
        print(f"Data wait clocks for issue={d['issue']} pending fetch={d['ifetch']} "
              f"RAM read={d['read']} write={d['write']} IO={d['io']} "
              f"including graphics select={d['gfx']} audio select={d['audio']}")
    if "picture" in start:
        pics = [frames[i]["picture"] for i in range(first, last + 1)]
        if any(int(p["f"]) != i for i, p in enumerate(pics, first)):
            raise ValueError("missing picture sample")
        changes = sum(a["hash"] != b["hash"] for a, b in zip(pics, pics[1:]))
        published = int(pics[-1]["published"]) - int(pics[0]["published"])
        refused = int(pics[-1]["refused"]) - int(pics[0]["refused"])
        print(f"Display flips={flips} changed pictures={changes} "
              f"changes/s={changes * 32000000 / ticks:.3f} published={published} refused={refused}")
    for name, r, w in (
        ("SDRAM pins", ram["pinR"], ram["pinW"]),
        ("PCM accepted", pcm["reads"] * 4, pcm["writes"] * 4),
        ("Graphics DDR3 requested", ram["ddrR"], ram["ddrW"]),
    ):
        rate = (r + w) * 32 / ticks
        print(f"{name} read={r} write={w} MB/s={rate:.6f}")
    print(f"SDRAM data beat utilization={(ram['pinR'] + ram['pinW']) * 50 / ram['mem']:.4f}%")
    print(f"Guest reads={ram['read']} prefetch={ram['ahead']} writes={ram['write']} "
          f"DMA observations={ram['dma']} refresh commands={ram['refresh']}")
    print(f"PCM reads={pcm['reads']} writes={pcm['writes']} delayed reads={pcm['delayed']} "
          f"total wait={pcm['wait']} max wait={end['PCM']['max']} SDRAM clocks")
    print(f"PCM mean wait={pcm['wait']/pcm['reads']:.4f} "
          f"mean latency={pcm['latency']/pcm['reads']:.4f} max latency={end['PCM']['slow']} SDRAM clocks")
    print(f"Simultaneous pending clocks={pcm['competing']} guest won={pcm['lost']} PCM won={pcm['won']}")
    print(f"Audio ticks={audio['samples']} voice samples={audio['feeds']} changed={audio['changes']} "
          f"nonzero={audio['nonzero']} scan mean={audio['cycles']/audio['scans']:.3f} "
          f"scan max={end['GUS']['max']} CPU clocks missed={audio['miss']}")
    print(f"PCM words written through flip {first}={start['PCM']['writes']}")
    print(f"Guest queue overlap with PCM service={pcm['pcmBusy']} memory clocks, CPU deny={audio['deny']}")
    if not ram["dma"]:
        guest = ram["pinR"] + ram["pinW"] - 4 * (pcm["reads"] + pcm["writes"])
        print(f"Non-PCM SDRAM traffic including prefetch={guest * 32 / ticks:.5f} MB/s")


def report(path):
    read_run(path, False)
    frames = snapshots(path)
    first = next((f for f in range(2, 14) if frames[f]["GUS"]["feeds"] and frames[f]["PCM"]["reads"]), None)
    if first is None:
        raise ValueError("no complete buffer interval with audio playback")
    print("Peaks start at flip 2. Interval counts are endpoint differences.")
    print("Full window including setup")
    interval(frames, 2)
    if first > 2:
        print(f"Playback from flip {first} through 14")
        interval(frames, first)
    if len(frames) > 14:
        if len(frames) != 38 or "picture" not in frames[38]:
            raise ValueError("incomplete extended capture")
        print("Playback from flip 14 through 38")
        interval(frames, 14, 38)


if __name__ == "__main__":
    report(Path(sys.argv[1]))
