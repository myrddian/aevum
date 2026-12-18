#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
"""Measure instruction availability at first dispatch and elapsed wait cycles."""
import re
import sys
from pathlib import Path


def samples(path):
    latest, frames = {}, {}
    for line in path.read_text().splitlines():
        kind = line.partition(' ')[0]
        if kind in ('L1', 'LOSS', 'DETAIL', 'DATA', 'RAM', 'GUS'):
            latest[kind] = {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", line)}
        if kind == 'FB':
            flip = int(line.split()[1])
            if latest['L1']['f'] != flip or latest['LOSS']['f'] != flip:
                raise ValueError("fetch counters missing")
            latest['CPU'] = {k: int(v) for k, v in re.findall(r'(\w+)=\s*(\d+)', line)}
            frames[flip] = latest
            latest = {}
    return frames


def report(data, first, last):
    def diff(group):
        return {k: v-data[first][group][k] for k, v in data[last][group].items()}
    c, i, w = diff('CPU'), diff('L1'), diff('LOSS')
    n, t = c['n'], c['t']
    assert (i['native'], i['t'], w['t']) == (n, t, t)
    wait = w['waits']
    assert diff('DETAIL')['fetch'] == wait
    causes = w['redirect'] + w['other'] + w['head'] + w['tail']
    assert abs(wait-causes-w['held']) <= 1  # registered waiting lags by one clock
    assert w['head']+w['tail'] == sum(w[k] for k in ('issue','accept','memory','reply','grant','noport'))
    print(f"FB {first}-{last}  {n:,} instructions  {t:,} clocks  IPC {n/t:.5f}")
    active = t - c['idle']
    if active:
        print(f"  Active clocks {active:,}  active IPC {n/active:.5f}  fetch wait {100*wait/active:.3f}% of active")
    for label, hits, total in (
        ("No dispatch retry", i['immediate'], n),
        ("First word", i['head'], n),
        ("Second word for wide instructions", i['tail'], i['wide']),
        ("Required words", i['head']+i['tail'], n+i['wide']),
        ("Complete instruction", i['full'], n),
        ("Shared CSC fast hits", i['shared'], i['requests']),
    ):
        if total:
            print(f"  {label} {hits:,} of {total:,}  {100*hits/total:.3f}%")
    print(f"  Misses {n-i['full']:,}  missing words {n+i['wide']-i['head']-i['tail']:,}"
          f"  fills {i['fills']:,}  CSC line requests {i['line']:,}")
    if wait:
        print(f"  Fetch waits {wait:,} ({100*wait/t:.3f}%), classified {causes:,}")
        print(f"  First and second word waits {w['head']:,} and {w['tail']:,}")
        for key in ('redirect','other','issue','accept','memory','reply','grant','noport','held'):
            print(f"  {key:12s} {w[key]:10,}  {w[key]*100/wait:6.2f}% of wait, {w[key]*100/t:6.2f}% of elapsed")
        print(f"  Pipeline busy during wait {w['overlap']:,}")
        print(f"  Miss at first lookup with fetch outstanding {i['late']:,}, already arriving {i['arriving']:,}")
    print(f"  SDRAM bytes {diff('RAM')['pinR']:,} read, {diff('RAM')['pinW']:,} written")


if __name__ == "__main__":
    snapshots = samples(Path(sys.argv[1]))
    for start, end in [(2, 14), (9, 14), (14, 38)]:
        if end in snapshots:
            report(snapshots, start, end)
