# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""How long the file explorer (/BIN/FILES) takes on the V2 desktop: its window opening, showing /DEMO, moving
down the list, a page of it, and copying a file of 2 MB on one disk and to another; and the RAM in use.
A measurement, not a test.

A time is the cycles from pushing the input to the last change of the window, in STEP cycle steps."""

import shutil
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration" / "gui"))

from about import disk_tool  # noqa: E402
from desk_shell import boot_shell  # noqa: E402
from lisp_demos import Machine  # noqa: E402
from compact_bench import CLOCK, DOWN, IMAGE, UP, motion, send, settle  # noqa: E402
from files_window import ARROW, COPY, FILES_ICON, PAGE_DOWN, PASTE, Files, click, control, go, tap  # noqa: E402
from menus import park  # noqa: E402
from object_bench import show, timed, used  # noqa: E402

BUILD = Path("build")
WINDOW = (224, 160, 800, 512)
RUNS = 3
TWO_MB = 2 << 20


def copied(m, folder):
    """The milliseconds until the status line no longer says that it copies."""
    go(m, folder)
    control(m, PASTE)
    for n in range(1, 400):
        m.step(CLOCK // 10)
        if not Files(m).status.startswith("Copying"):
            return n * 100
    raise AssertionError(Files(m).status)


def measure(m):
    console = boot_shell(m.tool, lambda: settle(m, 1))
    before = used(m, console)
    send(m, motion(*FILES_ICON))
    settle(m, 1)
    show("window opened", [timed(m, WINDOW, 6, DOWN, UP, DOWN, UP)])
    print(f"RAM in use: {before:,} KiB, with the window {used(m, console):,} KiB")
    click(m, *Files(m).node("BIN"))
    times = []
    for _ in range(RUNS):
        for name in ("DEMO", "BIN"):
            send(m, motion(*Files(m).node(name)))
            settle(m, 1)
            took = timed(m, WINDOW, 3, DOWN, UP)
            times += [took] if name == "DEMO" else []
    show("/DEMO shown, with all its kinds and sizes", times)
    go(m, "/DEMO")
    click(m, *Files(m).spot("LISP"))
    park(m)
    settle(m, 1)
    show("next row chosen", [timed(m, WINDOW, 0.4, *tap(ARROW["down"])) for _ in range(6)])
    show("a page further", [timed(m, WINDOW, 0.6, *tap(PAGE_DOWN))])
    go(m, "/WORK")
    click(m, *Files(m).spot("BIG.BIN"))
    control(m, COPY)
    print(f"2 MB copied on the same disk: {copied(m, '/MUSIC'):,} ms")
    print(f"2 MB copied to another disk: {copied(m, '/DISK3'):,} ms", flush=True)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk, other, big = (Path(tmp) / name for name in ("bench.img", "other.img", "big"))
        shutil.copyfile(IMAGE, disk)
        big.write_bytes(bytes(i * 7 & 255 for i in range(TWO_MB)))
        disk_tool(disk, "put", big, "/WORK/BIG.BIN")
        other.write_bytes(bytes(disk.stat().st_size))
        disk_tool(other, "format")
        with Machine(BUILD / "aevum-mcp", BUILD / "kernel.c32n", disk, "--disk", f"3={other}", "--disk-volatile",
                     "--graphics", "v2") as m:
            settle(m, 9)
            measure(m)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
