# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""What the class registry's scan and lookup cost on the compact V2 desktop, for the 21 shipped classes
and for 64: the scan at start, one gui_class_rescan, then one gui_class_find of the last class in the
table, which its search reaches last. A measurement, not a test (archive/research/perf-log.md, "Class
registry").

Each case boots its own copy of the desktop image, with the classes on it and build/gui-scan-bench
(tests/gui/scan_bench.HC) as /BIN/GUI. That GUI logs the clock edges between the start and the end of
its scan at start, so other tasks that run meanwhile count and no wait for a frame does. The class
probe (tests/integration/gui/class_probe.c) times each call as a program sees it, so both calls
include the wait for the desktop to take the request, which it does once a turn of its loop."""

import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration" / "gui"))

from classes import SHIPPED, Probe, image, rows, step, valid  # noqa: E402
from compact_bench import CLOCK, guest  # noqa: E402
from menus import BUILD, gui_log  # noqa: E402

MOST = 64


def measure(tmp, count):
    """The edges of the scan at start, a rescan and a find with count classes on the disk."""
    added = ["z%02d" % i for i in range(count - SHIPPED)]
    disk = image(tmp, "classes%d.img" % count, {name + ".CLS": valid(name) for name in added})
    subprocess.run([BUILD / "aevum-disk", disk, "write", BUILD / "gui-scan-bench", "/BIN/GUI"], check=True)
    with guest(BUILD, disk) as m:
        step(m, 8)
        scans = [line.split()[-1] for line in gui_log(m) if line.startswith("GUI class scan ")]
        assert len(scans) == 1, gui_log(m)
        probe = Probe(m)
        names = list(rows(probe))
        assert len(names) == count and set(added) <= set(names), names
        out = [line.split() for line in probe("time %s" % names[-1])]
        assert [line[0] for line in out] == ["EDGES", "EDGES"], out
        return int(scans[0]), int(out[0][1]), int(out[1][1])


def shown(edges):
    return "{:,} edges ({:.2f} ms)".format(edges, edges * 1000 / CLOCK)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        for count in (SHIPPED, MOST):
            start, rescan, find = measure(tmp, count)
            print("%d classes: start scan %s, rescan %s, find %s" % (count, shown(start), shown(rescan), shown(find)),
                  flush=True)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
