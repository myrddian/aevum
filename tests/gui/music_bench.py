# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Print how soon MUSIC sounds and moves under the compact GUI, against targets. A bench: it never fails on time."""

from pathlib import Path

from compact_bench import guest
from compact_handoff import music


if __name__ == "__main__":
    with guest(Path("build")) as machine:
        heard, live, seen = music(machine)
    gap = max(b - a for a, b in zip(seen, seen[1:]))
    # All but the gap move by a few frames with the phase of other tasks' wakes (perf-log.md).
    for name, value, target in (("first sound", heard, 2), ("LIVE button", live, 10), ("first step", seen[0], 10),
                                ("second bar", seen[16], 142), ("longest step gap", gap, 22)):
        print(f"{name:<17}{value:>4} frames, target {target}{'' if value <= target else '  MISSED'}")
