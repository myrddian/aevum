# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Console windows as TERM (system/gui/term_open.HC) on desktop-v2.img, whose BOOT.CFG says TERM=ON
and DESKTOP=ON: the boot shells of MAIN and DESKTOP, a program run from the command line and split's
SHELL open in TERM, with no text pane (no console of the GUI's but the rescue console, no GUI open
line). DESKTOP's boot TERM opens at the size of the text pane it replaces. With /BIN/TERM removed
from the disk, the same open text panes, as with TERM=OFF, and a frame whose shell TERM ends without
a window gets a text pane SHELL in its place.

A TERM's console is the one its task owns (console_list); TERM's program is its child, so each TERM
console shows SHELL's banner."""

import shutil
import subprocess
import sys
import tempfile
from contextlib import contextmanager
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from lisp_demos import Machine  # noqa: E402
from term import Term, gui_consoles  # noqa: E402

BANNER = "AEVUM shell"


def opened(t):
    """The GUI's text pane opens logged on console 1: GUI open P C PATH."""
    return [line for line in t.log() if line.startswith("GUI open")]


def shells_open(t, count):
    """Waits for count text panes with SHELL. The GUI logs a lost shell before it opens the pane."""
    t.wait(lambda: len(opened(t)) >= count, "%d text panes" % count)
    assert [line.split()[-1] for line in opened(t)] == ["/BIN/SHELL"] * count, opened(t)


def terms_with_shells(t, count, what):
    """Waits for count TERMs, each with a console that shows SHELL's banner."""
    def ready():
        tasks = t.task_ids("TERM")
        consoles = [t.console_of(task) for task in tasks]
        return len(tasks) == count and all(c and any(BANNER in s for s in t.lines(c)) for c in consoles)

    t.wait(ready, what)


def term_default(t):
    """At boot MAIN's shell is a TERM in a reserved tile and DESKTOP's a floating TERM window. A program
    run from DESKTOP's command line opens in a third TERM, and split in MAIN keeps a tile for a fourth.
    The GUI owns no console but the rescue console's, and logs no text pane open."""
    terms_with_shells(t, 2, "two boot TERMs with SHELL")
    assert any(line.startswith("GUI reserve 0 ") for line in t.log()), t.log()
    # DESKTOP's TERM, the later of the two, has the body of a 560 x 352 text pane window: 67 x 20 cells.
    assert t.size(t.console_of(max(t.task_ids("TERM")))) == (67, 20), t.m.tool("console_list")
    assert gui_consoles(t) == [2], gui_consoles(t)
    t.command("shell")
    terms_with_shells(t, 3, "SHELL from the command line in a TERM")
    t.command("frame MAIN")
    t.wait(lambda: "GUI frame MAIN" in t.log(), "the switch to MAIN")
    t.command("split")
    terms_with_shells(t, 4, "split's SHELL in a TERM")
    assert any(line.startswith("GUI reserve ") and not line.startswith("GUI reserve 0 ") for line in t.log()), t.log()
    assert gui_consoles(t) == [2], gui_consoles(t)
    assert not opened(t), opened(t)
    # No upload was refused: the GUI never writes what a list or frame in flight reads (ruling R18).
    v2 = t.m.tool("video_inspect")["v2"]
    assert not (v2["upload_refusals"] or v2["commit_refusals"]), v2


def term_fallback(t):
    """With no /BIN/TERM, the boot shells, a program from the command line and split open text panes."""
    t.wait(lambda: len(opened(t)) == 2, "two boot text panes")
    assert all(line.endswith("/BIN/SHELL") for line in opened(t)), opened(t)
    assert sum(line.startswith("GUI term error") for line in t.log()) == 2, t.log()
    t.command("shell")
    t.wait(lambda: len(opened(t)) == 3, "a text pane for SHELL")
    t.command("frame MAIN")
    t.command("split")
    t.wait(lambda: len(opened(t)) == 4, "a text pane for split")
    assert not t.task_ids("TERM"), t.names()
    assert len(gui_consoles(t)) == 5, gui_consoles(t)


def textures(t):
    """The window textures the desktop holds, from the GUI surface line a zoom of DESKTOP's boot TERM
    window logs, and the one its restore logs."""
    counts = []
    for x, y in ((667, 103), (988, 24)):
        t.click(x, y, ticks=3)
        counts.append([line for line in t.log() if line.startswith("GUI surface")][-1].split()[-1])
    return counts


def term_flash_textures(t):
    """Five windows each close in the desktop turn of their first draw list, which runs on the GPU
    with a fresh texture, retiring the old one (GpuFresh), and in five more such turns a window closes
    and another opens and closes in its slot: the desktop holds as many textures after them as before,
    and no frame failed releasing one."""
    terms_with_shells(t, 2, "two boot TERMs with SHELL")
    console = t.console_of(max(t.task_ids("TERM")))
    before = textures(t)
    t.m.tool("console_send", id=console, text="/BIN/FLASH\n")
    t.wait(lambda: any(line.startswith("FLASH ") for line in t.lines(console)), "the flashes", ticks=80)
    assert "FLASH DONE" in t.lines(console), t.lines(console)
    t.step(4)
    assert textures(t) == before, (textures(t), before)
    # No retired texture was still named by an open draft when it was released (a BUSY release
    # fails the frame and is logged once as a look error).
    assert not any(line.startswith("GUI look error") for line in t.log()), t.log()


def term_focus_kept(t):
    """Pixel (slot 2) opens from its icon and has the focus. A shell starts in TERM, and the user focuses
    the boot TERM (slot 1) before the new TERM's window comes: that window (slot 3) opens unfocused, so
    the focus stays on slot 1 (ruling R15)."""
    terms_with_shells(t, 2, "two boot TERMs with SHELL")
    t.click(60, 228)
    t.wait(lambda: t.log()[-1:] == ["GUI focus 2"] or "GUI focus 2" in t.log()[-3:], "Pixel's window")
    t.command("shell", ticks=0)
    t.click(300, 104)
    terms_with_shells(t, 3, "the new TERM's SHELL")
    t.step(4)
    focus = [line for line in t.log() if line.startswith("GUI focus")]
    assert focus[-2:] == ["GUI focus 2", "GUI focus 1"], t.log()


def term_lost_shell(t):
    """A /BIN/TERM that ends at once: MAIN's reserved tile, DESKTOP and a new frame each get a text pane
    SHELL in place of their shell TERM."""
    t.wait(lambda: len(lost(t)) == 2, "text panes for the two boot shells", ticks=80)
    t.command("frame NEW")
    t.wait(lambda: len(lost(t)) == 3, "a text pane for the new frame's shell", ticks=80)
    shells_open(t, 3)
    assert len(gui_consoles(t)) == 4, gui_consoles(t)


def term_slow_tile(t):
    """A /BIN/TERM that opens no window for 9 s: MAIN's tile runs out at 5 s and becomes a text pane
    SHELL, and that TERM is ended with it, so it cannot open a second shell later; DESKTOP's, still
    awaited, runs on. Once it ends with no window, DESKTOP gets a text pane SHELL too."""
    # The GUI starts about 3 s into the boot, a little later or earlier as the disk's files grow.
    t.wait(lambda: len(t.task_ids("TERM")) == 2, "MAIN's and DESKTOP's TERM", ticks=2)
    main_term, desk_term = sorted(t.task_ids("TERM"))
    t.wait(lambda: len(lost(t)) >= 1, "MAIN's tile to run out", ticks=200)
    assert lost(t) == ["GUI term shell lost"] and t.task_ids("TERM") == [desk_term], (t.names(), lost(t))
    t.wait(lambda: len(lost(t)) == 2, "DESKTOP's TERM to end with no window", ticks=200)
    assert not t.task_ids("TERM"), t.names()
    shells_open(t, 2)


def lost(t):
    return [line for line in t.log() if line == "GUI term shell lost"]


@contextmanager
def boot(image, seconds=8, kernel="build/kernel.c32n"):
    with Machine("build/aevum-mcp", kernel, image, "--graphics", "v2") as m:
        t = Term(m)
        t.step(seconds)
        yield t


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "term.img"
        shutil.copyfile("build/desktop-v2.img", disk)
        with boot(disk) as t:
            term_default(t)
        print("PASS term_default")
        with boot(disk) as t:
            term_focus_kept(t)
        print("PASS term_focus_kept")
        subprocess.run(["build/aevum-disk", disk, "put", "build/term-flash", "/BIN/FLASH"], check=True)
        for kernel in ("build/kernel.c32n", "build/kernel-supervisor.c32n"):
            with boot(disk, kernel=kernel) as t:
                term_flash_textures(t)
        print("PASS term_flash_textures")
        subprocess.run(["build/aevum-disk", disk, "rm", "/BIN/TERM"], check=True)
        with boot(disk) as t:
            term_fallback(t)
        print("PASS term_fallback")
        subprocess.run(["build/aevum-disk", disk, "put", "build/term-quits", "/BIN/TERM"], check=True)
        with boot(disk) as t:
            term_lost_shell(t)
        print("PASS term_lost_shell")
        subprocess.run(["build/aevum-disk", disk, "write", "build/term-slow", "/BIN/TERM"], check=True)
        with boot(disk, 3) as t:
            term_slow_tile(t)
        print("PASS term_slow_tile")
    print("The desktop opens console windows in TERM, and text panes when TERM is missing")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
