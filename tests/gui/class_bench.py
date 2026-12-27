# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""What the object server costs on the compact V2 desktop. A measurement, not a test
(archive/research/perf-log.md, "Object server").

The registry, for the 21 shipped classes and for 64: the server's first scan, one obj_class_rescan, then one
obj_class_find of the last class in the table, which its search reaches last. The image has
build/objserv-scan-bench (scan_bench.HC) as /BIN/OBJSERV. That server logs the clock edges between the start
and the end of its first scan, so other tasks that run meanwhile count. The class probe
(tests/integration/objserv/class_probe.c) times each call as a program sees it.

The desktop, with the shipped server and without a SERVICE= line: when the task GUI is there and when its
first frame is, from power on and to a millisecond, then what the page pool holds once it is idle.

The machine is deterministic, so each of the three runs of a case boots with a comment of another length in
BOOT.CFG, and its timed calls start at another point of a frame. The guests run at once, which their clock
does not notice."""

import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration" / "gui"))

from classes import service  # noqa: E402
from compact_bench import CLOCK, IMAGE, guest, settle  # noqa: E402
from desk_shell import boot_shell  # noqa: E402
from menus import BUILD, gui_log  # noqa: E402
from objserv import SHIPPED, Probe, image, rows, valid  # noqa: E402

MOST = 64
RUNS = 3
LINE = "SERVICE=/BIN/OBJSERV\n"
BOOT_LIMIT = 10_000  # milliseconds


def varied(disk, line, run):
    """Gives the image the service line and a comment that shifts the boot a little with run."""
    service(disk, line + "#" * (150 * run) + "\n")


def registry(tmp, count, run):
    """The edges of the first scan, a rescan and a find with count classes on the disk."""
    folder = Path(tmp) / ("classes%d-%d" % (count, run))
    folder.mkdir()
    added = ["z%02d" % i for i in range(count - SHIPPED)]
    disk = image(folder, IMAGE, "disk.img", {name + ".CLS": valid(name) for name in added})
    varied(disk, LINE, run)
    subprocess.run([BUILD / "aevum-disk", disk, "write", BUILD / "objserv-scan-bench", "/BIN/OBJSERV"], check=True)
    with guest(BUILD, disk) as m:
        settle(m, 8)
        scans = [line.split()[-1] for line in gui_log(m) if line.startswith("OBJSERV scan ")]
        assert len(scans) == 1, gui_log(m)
        probe = Probe(m, boot_shell(m.tool, lambda: settle(m, 1)), lambda m: settle(m, 1))
        names = list(rows(probe))
        assert len(names) == count and set(added) <= set(names), names
        m.step(1 + run * CLOCK // 180)  # a third of a frame for each run
        out = [line.split() for line in probe("time %s" % names[-1])]
        assert [line[0] for line in out] == ["EDGES", "EDGES"], out
        return int(scans[0]), int(out[0][1]), int(out[1][1])


def gui_runs(m):
    try:
        return any(task["name"] == "GUI" for task in m.tool("task_list")["tasks"])
    except RuntimeError:
        return False  # the kernel is not there yet


def desktop(tmp, line, run):
    """The milliseconds from power on to the task GUI and to its first frame, and the KiB of the pool in use."""
    folder = Path(tmp) / ("desktop%d-%d" % (len(line), run))
    folder.mkdir()
    disk = image(folder, IMAGE, "disk.img", {})
    varied(disk, line, run)
    started = None
    with guest(BUILD, disk) as m:
        for now in range(1, BOOT_LIMIT):
            m.step(CLOCK // 1000)
            if started is None:
                started = now if gui_runs(m) else None
                continue
            state = m.tool("video_inspect")
            if state["width"] == 1024 and state["v2"]["frame_published"]:
                break
        else:
            raise AssertionError(("no frame", m.console()))
        settle(m, 8)
        names = [task["name"] for task in m.tool("task_list")["tasks"]]
        assert ("OBJSERV" in names) == bool(line), names
        out = m.tool("guest.run", path="/BIN/MEM", args=[])["output"].splitlines()
        pool = [row.split() for row in out if row.startswith("Page pool: ")]
        return started, now, int(pool[0][2])


def shown(edges):
    return "{:,} edges ({:.2f} ms)".format(edges, edges * 1000 / CLOCK)


def main():
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(4 * RUNS) as pool:
        scans = [(count, run, pool.submit(registry, tmp, count, run)) for count in (SHIPPED, MOST) for run in range(RUNS)]
        boots = [(line, run, pool.submit(desktop, tmp, line, run)) for line in (LINE, "") for run in range(RUNS)]
        for count, run, done in scans:
            print("%d classes, run %d: first scan %s, rescan %s, find %s"
                  % (count, run + 1, *map(shown, done.result())), flush=True)
        for line, run, done in boots:
            print("desktop %s service, run %d: GUI at %d ms, first frame at %d ms, pool %d KiB used"
                  % ("with" if line else "without", run + 1, *done.result()), flush=True)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
