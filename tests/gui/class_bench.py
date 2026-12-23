# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""What the class registry's scan and lookup cost on the compact V2 desktop, for the 21 shipped classes
and for 64: the object server's first scan, one obj_class_rescan, then one obj_class_find of the last class
in the table, which its search reaches last. A measurement, not a test (archive/research/perf-log.md, "Class
registry").

Each case boots its own copy of the desktop image, with the classes on it and build/objserv-scan-bench
(tests/gui/scan_bench.HC) as /BIN/OBJSERV. That server logs the clock edges between the start and the end of
its first scan, so other tasks that run meanwhile count. The class probe
(tests/integration/objserv/class_probe.c) times each call as a program sees it."""

import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration" / "gui"))

from compact_bench import CLOCK, IMAGE, guest, settle  # noqa: E402
from desk_shell import boot_shell  # noqa: E402
from menus import BUILD, gui_log  # noqa: E402
from objserv import SHIPPED, Probe, image, rows, valid  # noqa: E402

MOST = 64


def measure(tmp, count):
    """The edges of the first scan, a rescan and a find with count classes on the disk."""
    added = ["z%02d" % i for i in range(count - SHIPPED)]
    disk = image(tmp, IMAGE, "classes%d.img" % count, {name + ".CLS": valid(name) for name in added})
    subprocess.run([BUILD / "aevum-disk", disk, "write", BUILD / "objserv-scan-bench", "/BIN/OBJSERV"], check=True)
    with guest(BUILD, disk) as m:
        settle(m, 8)
        scans = [line.split()[-1] for line in gui_log(m) if line.startswith("OBJSERV scan ")]
        assert len(scans) == 1, gui_log(m)
        probe = Probe(m, boot_shell(m.tool, lambda: settle(m, 1)), lambda m: settle(m, 1))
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
            print("%d classes: first scan %s, rescan %s, find %s" % (count, shown(start), shown(rescan), shown(find)),
                  flush=True)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
