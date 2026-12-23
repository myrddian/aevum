# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""What the class registry's scan and lookup cost on the compact V2 desktop, for the 21 shipped classes
and for 64: one gui_class_rescan, then one gui_class_find of the last class in the table, which its
search reaches last. A measurement, not a test (archive/research/perf-log.md, "Class registry").

Each case boots its own copy of the desktop image and checks how many classes were loaded before it
measures. The class probe (tests/integration/gui/class_probe.c) times each call in clock edges as a
program sees it, so both include the wait for the desktop to take the request, which it does once a
turn of its loop."""

import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration" / "gui"))

from classes import SHIPPED, Probe, image, rows, step  # noqa: E402
from compact_bench import CLOCK, guest  # noqa: E402
from menus import BUILD  # noqa: E402

MOST = 64


def measure(tmp, count):
    """The edges of a rescan and of a find with count classes on the disk."""
    with guest(BUILD, image(tmp, "classes%d.img" % count, {})) as m:
        step(m, 8)
        probe = Probe(m)
        added = count - SHIPPED
        if added:
            assert probe("fill %d" % added) == ["FILLED"]
        assert probe("rescan") == ["RESCAN %d" % count]
        names = list(rows(probe))
        assert len(names) == count and {"z%02d" % i for i in range(added)} <= set(names), names
        out = [line.split() for line in probe("time %s" % names[-1])]
        assert [line[0] for line in out] == ["EDGES", "EDGES"], out
        return int(out[0][1]), int(out[1][1])


def shown(edges):
    return "{:,} edges ({:.2f} ms)".format(edges, edges * 1000 / CLOCK)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        for count in (SHIPPED, MOST):
            rescan, find = measure(tmp, count)
            print("%d classes: rescan %s, find %s" % (count, shown(rescan), shown(find)), flush=True)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
