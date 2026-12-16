# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Generate identical native slot loops for board builds 66 through 69."""

import struct
import sys
from pathlib import Path

version = 3 if sys.argv[1:] == ["--legacy-header"] else 4
for reads in (False, True):
    w = []
    # Each iteration executes 127 short opcodes followed by one short jump.
    # Initialize 256 bytes through the CPU to warm cache tags and payloads.
    for _ in range(63):
        w.append(1 << 31 | 16 << 26 | 2 << 11)  # STORE zero via A1
        w.append(2 << 41 | 1 << 31 | 18 << 26 | 1 << 24 | 1 << 16)
    w.append(13 << 41 | 17 << 26 | 2 << 24 | 1 << 16 | 16 << 5)
    w.append(1 << 31 | 1 << 26 | 2 << 11)  # low slot zero, high slot opcode 1
    w.append(4 << 60 | 16 << 26 | 2 << 24 | 18 << 16)  # NPC = 0
    targets = [4096] * 1024
    targets[0] = len(w)
    if reads:
        w.append(16 << 26 | 1 << 11 | 1 << 24 | 6 << 16)  # read RAM[0] into A6
    w.append(4 << 60 | 2 << 41 | 7 << 31 | 17 << 26 | 1 << 24 | 7 << 16)
    targets[1] = len(w)
    w.append(4 << 60 | 16 << 26 | 2 << 24 | 18 << 16)
    w.extend([6 << 60] * (4096 - len(w)))
    Path("reads.uco" if reads else "fetch.uco").write_bytes(
        struct.pack("<4sI4096Q1024H", b"C32U", version, *w, *targets))
