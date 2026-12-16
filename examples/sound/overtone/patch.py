# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Assemble the voice, two interpolated tables and four interleaved FX lanes."""
from itertools import zip_longest
from math import sin, tau
from pathlib import Path


def room(i):
    # Odd delay addresses partitioned into four lines of unequal length.
    # Read all four ends before replacing any. Normalized Hadamard feedback
    # spreads each reflection over the other lines, with one pole per return.
    ends = [0, 1877, 4456, 7619, 11740]
    ops = [f"DREAD R{j+1}, {1+2*t}" for j, t in enumerate(ends[:4])]
    for j in range(1, 4):
        sign = "SUB" if (i & j) in (1, 2) else "ADD"
        ops.append(f"{sign} R1, R1, R{j+1}")
    ops += [
        "ASR R1, R1, 1", "CLIP R1, R1", "LOAD R2, 0",
        "LIT R3, 18800", "MUL R1, R1, R3",
        "LIT R3, 10400", "MUL R2, R2, R3", "ADD R1, R1, R2",
        "RAMP R1, R1, R0, 2", "STORE R1, 0", f"INPUT R2, {i % 2}", "ASR R2, R2, 2",
        "ADD R1, R1, R2", "CLIP R1, R1", f"DWRITE R1, {1+2*ends[i+1]}",
    ]
    return ops


def output(i, taps, echo):
    ops = room(i)
    for j, t in enumerate(taps):
        ops.append(f"DREAD R{j+1}, {1+2*t}")
    return ops + [
        "ADD R1, R1, R2", "SUB R1, R1, R3", "ADD R1, R1, R4",
        "CLIP R1, R1", "PARAM R2, 29", "MUL R1, R1, R2",
        f"DREAD R2, {32768-2*echo}", "PARAM R3, 28", "MUL R2, R2, R3",
        "ADD R1, R1, R2", f"INPUT R2, {i}", "ADD R1, R1, R2",
        "CLIP R1, R1", "RIGHT R1" if i else "LEFT R1",
    ]


def delay():
    # Even addresses hold a filtered 300 ms repeat with a second 225 ms tap.
    return room(2) + [
        "DREAD R1, 6308", "LOAD R2, 1", "ADD R2, R2, R1",
        "ASR R2, R2, 1", "STORE R2, 1", "ASR R2, R2, 1",
        "INPUT R3, 0", "INPUT R4, 1", "ADD R3, R3, R4", "ASR R3, R3, 1",
        "ADD R2, R2, R3", "CLIP R2, R2", "RAMP R2, R2, R0, 1", "DWRITE R2, 0",
    ]


print(".version 2\n.patch 0x4f565402\n.voices 8")
for n in range(512):
    a = tau * n / 512
    warm = sum(w * sin(k*a) for k, w in enumerate([0, .58, .21, .12, .06, .03]))
    print(f".wave {n}, {round(17500*sin(a))}")
    print(f".wave {n+512}, {round(17500*warm)}")
print(Path(__file__).with_name("voice.asm").read_text())
print(".fx")
lanes = [output(0, [997, 2183, 6113, 7907], 9923),
         output(1, [389, 3091, 4703, 9899], 13230), delay(), room(3)]
for group in zip_longest(*lanes, fillvalue="NOP"):
    for op in group:
        print("    " + op)
