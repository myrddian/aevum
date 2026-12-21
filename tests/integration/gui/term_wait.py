# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""TERM's wait between turns (system/term/wait.c) on desktop-v2.img, DESKTOP's boot TERM: idle, its main
task waits on its window's port (blocked, not in a timed sleep) beside its watcher thread; output
the desktop never posts, typed straight into its console, still reaches the screen; a key the
desktop posts is echoed; and a program that rewrites the same cell without end, which changes the
console and no cell, leaves the main task waiting rather than spinning."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from lisp_demos import Machine  # noqa: E402
from term import Term  # noqa: E402

WINDOW = (144, 96, 560, 352)  # DESKTOP's boot TERM window (term_boot.py term_default)


def tasks(t):
    return t.m.tool("task_list")["tasks"]


def state(t, task):
    return next(x["state"] for x in tasks(t) if x["id"] == task)


def blocked_share(t, task, samples=50, step=20_000):
    """The share of samples, step cycles apart, in which task is blocked."""
    count = 0
    for _ in range(samples):
        t.m.step(step)
        count += state(t, task) == "blocked"
    return count / samples


def changes_within(t, cycles, act):
    """Whether TERM's window changes within cycles of act, after it has held still."""
    before = t.region(*WINDOW)
    act()
    for _ in range(cycles // 250_000):
        t.m.step(250_000)
        if t.region(*WINDOW) != before:
            return True
    return False


def term_idle_waits(t, task):
    watchers = [x for x in tasks(t) if x["name"] == "TERMWAKE"]
    assert len(watchers) == 2, tasks(t)  # one beside each boot TERM
    share = blocked_share(t, task)
    assert share >= 0.8, share


def term_output_wakes(t, console):
    """Characters pushed into TERM's console, not through the desktop: SHELL echoes them, and only the
    watcher tells TERM."""
    t.step(4)
    assert changes_within(t, 8_000_000, lambda: t.m.tool("console_send", id=console, text="xyz"))
    t.wait(lambda: any(line.endswith("xyz") for line in t.lines(console)), "xyz in TERM's console")


def term_key_wakes(t, console):
    t.click(WINDOW[0] + 200, WINDOW[1] + 200, ticks=4)
    assert changes_within(t, 8_000_000, lambda: t.act(0x07000000 | ord("w"), ticks=0))
    t.wait(lambda: any(line.endswith("xyzw") for line in t.lines(console)), "w typed into TERM")


def term_no_spin(t, task, console):
    t.m.tool("console_send", id=console, text="\b\b\b\brun /BIN/SAME\n")
    t.wait(lambda: "SAME" in t.lines(console), "the probe to start")
    share = blocked_share(t, task)
    t.m.tool("console_send", id=console, text="q")
    t.wait(lambda: t.lines(console)[-1].startswith("/>"), "the probe to end")
    assert share >= 0.5, share


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "term.img"
        shutil.copyfile("build/desktop-v2.img", disk)
        subprocess.run(["build/cons32-disk", disk, "put", "build/term-same", "/BIN/SAME"], check=True)
        with Machine("build/cons32-mcp", "build/kernel.c32n", disk, "--graphics", "v2") as m:
            t = Term(m)
            t.step(10)
            task = max(t.task_ids("TERM"))
            console = t.console_of(task)
            t.wait(lambda: t.lines(console), "SHELL's prompt in DESKTOP's TERM")
            term_idle_waits(t, task)
            print("PASS term_idle_waits")
            term_output_wakes(t, console)
            print("PASS term_output_wakes")
            term_key_wakes(t, console)
            print("PASS term_key_wakes")
            term_no_spin(t, task, console)
            print("PASS term_no_spin")
    print("TERM waits for its input and its console's changes, and does not spin on changes that draw nothing")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
