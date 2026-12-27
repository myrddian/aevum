# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""The About window (/BIN/ABOUT, system/about) on the compact V2 desktop. The System corner opens it, and
its rows are read back from the raster: the kernel's release as the shell's ver prints it, and a display,
memory, disk, frame rate and uptime that are plausible and follow what the machine does. A second choice
raises the open window, also when it is minimised or MAIN shows, and never starts a second one. OK,
Return, Escape and the close box each close it, and it follows a theme change. On disks of their own: no
/BIN/ABOUT, or one that ends without a window, gives a message in the bar, as a full desktop does; with no
toolbar atlas the window opens the same; a shell in another volume still gets the system disk's figure, and
a full disk reads 0.0 MiB."""

import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from desk_shell import boot_shell  # noqa: E402
from lisp_demos import Machine  # noqa: E402
from compact_bench import CLOCK, DOWN, IMAGE, UP, motion, pixels, send, settle  # noqa: E402
from menus import (BOTTOM, ENTER, ESCAPE, F9, F10, GEAR_X, GLYPHS, TOP, act, char, click, command, gui_log,  # noqa: E402
                   open_menu, park, tap, text)

BUILD = Path("build")
TITLE = "About AEVUM"
# With only the shell open the window comes second in the cascade: at (256, 144), 360 wide, its body 16
# below. Its text starts 24 in; the rows are 20 apart, their values 96 right of their names.
X, Y, WIDTH = 256, 144, 360
TEXT_X, VALUE_X, ROWS_Y, ROW_H = X + 24, X + 120, 262, 20
OK = (X + WIDTH - 60, 468)
MINIMISE, CLOSE = (X + WIDTH - 60, Y + 8), (X + WIDTH - 12, Y + 8)
NAMES = ["Kernel", "Display", "Memory", "Disk", "Frame rate", "Uptime"]
NOTE_END = 123


def read(m, x, y, length):
    """The classic font's text at pixel (x, y), as menus.text reads a cell row."""
    out = ""
    for i in range(length):
        data = pixels(m, x + 8 * i, y, 8, 16)
        rows = bytes(sum((p != data[0]) << (7 - j) for j, p in enumerate(data[r:r + 8]))
                     for r in range(8 * TOP, 8 * BOTTOM, 8))
        out += GLYPHS.get(rows, "?")
    return out.rstrip()


def figures(m):
    names = [read(m, TEXT_X, ROWS_Y + ROW_H * i, 11) for i in range(len(NAMES))]
    assert names == NAMES, names
    return {name: read(m, VALUE_X, ROWS_Y + ROW_H * i, 26) for i, name in enumerate(NAMES)}


def running(m):
    return [t["name"] for t in m.tool("task_list")["tasks"]].count("ABOUT")


def shown(m):
    return read(m, TEXT_X, ROWS_Y, 11) == "Kernel"


def item(m):
    """Opens the System corner and returns where its About AEVUM is. The card is as wide as its longest
    item."""
    open_menu(m, GEAR_X)
    rows = [row for row in range(1, 20) if TITLE in text(m, 108, row, 19)]
    assert rows, [text(m, 108, row, 19) for row in range(1, 20)]
    # The last one: an open About window is in the card's window list too, by the same name.
    return GEAR_X, 16 * rows[-1] + 8


def opened(m):
    click(m, *item(m))
    park(m)
    settle(m, 1)
    assert shown(m) and running(m) == 1, (running(m), gui_log(m)[-4:])


def closed(m, how):
    settle(m, 1)
    assert not shown(m) and running(m) == 0, (how, running(m), gui_log(m)[-4:])


def seconds(uptime):
    assert re.fullmatch(r"\d\d:\d\d:\d\d", uptime), uptime
    h, m, s = map(int, uptime.split(":"))
    return 3600 * h + 60 * m + s


def mebibytes(value, form):
    found = re.fullmatch(form, value)
    assert found, value
    return float(found.group(1))


def rate(shown_figures):
    return int(re.fullmatch(r"(\d+) per second", shown_figures["Frame rate"]).group(1))


def shell_lines(m, console):
    return [line for line in m.tool("console_cells", id=console)["lines"] if line]


def shell_run(m, console, line):
    """Runs line in DESKTOP's shell and returns what it printed, once the prompt is back."""
    before = len(shell_lines(m, console))
    m.tool("console_send", id=console, text=line + "\n")
    for _ in range(30):
        settle(m, 1)
        printed = shell_lines(m, console)[before:]
        if printed and re.fullmatch(r"/\S*>", printed[-1]):
            return printed[:-1]
    raise AssertionError((line, shell_lines(m, console)))


def release(m, console):
    found = [line.split()[-1] for line in shell_run(m, console, "ver") if line.startswith("AEVUM kernel ")]
    assert len(found) == 1, found
    return found[0]


def plausible(m, kernel):
    got = figures(m)
    assert got["Kernel"] == kernel, (got, kernel)
    assert got["Display"] == "Graphics V2, 1024 x 768", got
    assert 1 < mebibytes(got["Memory"], r"(\d+\.\d) MiB free of 32 MiB") < 32, got
    assert 0 < mebibytes(got["Disk"], r"(\d+\.\d) MiB free") < 32, got
    assert 0 < seconds(got["Uptime"]) < 600 and rate(got) <= 60, got


def figures_update(m, console):
    """The clock follows the machine's, the disk a file's copy, and the rate the pointer's motion."""
    before = figures(m)
    settle(m, 3)
    after = figures(m)
    assert 2 <= seconds(after["Uptime"]) - seconds(before["Uptime"]) <= 4, (before, after)
    shell_run(m, console, "cp /BIN/GUI /HOME/COPY")
    settle(m, 2)
    copied = figures(m)
    form = r"(\d+\.\d) MiB free"
    assert mebibytes(copied["Disk"], form) < mebibytes(before["Disk"], form), (before, copied)
    for i in range(150):
        send(m, motion(700 + i % 60 * 4, 600))
        m.step(CLOCK // 60)
    moving = rate(figures(m))
    settle(m, 3)
    quiet = rate(figures(m))
    assert moving > quiet, (moving, quiet)


def one_window(m):
    """Choosing it again raises and focuses it, over the shell and when it is minimised."""
    click(m, 200, 104)
    assert text(m, 1, 0, 4) == "Term" and running(m) == 1, text(m, 1, 0, 12)
    opened(m)
    assert text(m, 2, 0, 7) == "Desktop", text(m, 1, 0, 12)
    click(m, *MINIMISE)
    park(m)
    assert not shown(m) and running(m) == 1, "the window did not minimise"
    opened(m)


def closes(m, console):
    """Each way of closing it, with the window opened again between them."""
    click(m, *OK)
    closed(m, "OK")
    for how, events in (("Return", [*tap(ENTER), char("\r")]), ("Escape", [*tap(ESCAPE), char("\x1b")])):
        opened(m)
        act(m, *events)
        closed(m, how)
    opened(m)
    click(m, *CLOSE)
    closed(m, "the close box")
    # Neither key reached the shell that has the focus again.
    assert shell_lines(m, console)[-1] == "/>", shell_lines(m, console)[-3:]


def theme_change(m):
    opened(m)
    before = pixels(m, X + 4, Y + 20, 1, 1)
    command(m, "theme WORK")
    settle(m, 1)
    assert pixels(m, X + 4, Y + 20, 1, 1) != before and shown(m), "the window kept FRIENDLY's colours"
    figures(m)
    command(m, "theme FRIENDLY")
    settle(m, 1)
    assert pixels(m, X + 4, Y + 20, 1, 1) == before and shown(m), "the window kept WORK's colours"


def frame(m):
    """The frame the GUI last logged that it shows."""
    return [line for line in gui_log(m) if line.startswith("GUI frame ")][-1].split()[-1]


def from_main(m):
    """MAIN has no System corner, but its Run box takes about: DESKTOP shows with the window, opened or
    raised, and F9 goes back."""
    for again in (False, True):
        command(m, "frame MAIN")
        assert frame(m) == "MAIN" and not shown(m), gui_log(m)[-6:]
        command(m, "about")
        settle(m, 2)
        assert frame(m) == "DESKTOP" and shown(m) and running(m) == 1, (again, gui_log(m)[-6:])
        act(m, *tap(F9))
        assert frame(m) == "MAIN", (again, gui_log(m)[-6:])
        act(m, *tap(F9))
        settle(m, 1)
    act(m, *tap(ESCAPE), char("\x1b"))
    closed(m, "Escape after MAIN")


def two_at_once(m):
    """Two commands in one drain, before the first one's window: still one program."""
    line = [*tap(F10), *[char(c) for c in "about\n"]]
    act(m, *line, *line)
    settle(m, 2)
    assert shown(m) and running(m) == 1, running(m)
    act(m, *tap(ESCAPE), char("\x1b"))
    closed(m, "Escape after two")


def desktop(m):
    console = boot_shell(m.tool, lambda: settle(m, 1))
    kernel = release(m, console)
    opened(m)
    print("PASS opens_from_corner")
    plausible(m, kernel)
    print("PASS plausible")
    figures_update(m, console)
    print("PASS figures_update")
    one_window(m)
    print("PASS one_window")
    closes(m, console)
    print("PASS closes")
    theme_change(m)
    print("PASS theme_change")
    click(m, *OK)
    closed(m, "OK after the themes")
    for check in (from_main, two_at_once):
        check(m)
        print("PASS", check.__name__)


def full_desktop(m):
    """With DESKTOP full, the corner asks for a window to be closed, and a shell says the same."""
    console = boot_shell(m.tool, lambda: settle(m, 1))
    for _ in range(11):
        command(m, "shell")
        settle(m, 2)
    click(m, *item(m))
    note = "Close a window first"
    assert text(m, NOTE_END - len(note), 0, len(note)) == note, text(m, 80, 0, 43)
    assert running(m) == 0
    printed = shell_run(m, console, "about")
    assert "ABOUT: no room for another window. Close one first." in printed, printed
    assert running(m) == 0


def from_shell(m):
    """Started in /HOME, a second disk, it still shows the system disk's space. The GUI keeps a window
    of its own beside it."""
    console = boot_shell(m.tool, lambda: settle(m, 1))
    opened(m)
    system = figures(m)["Disk"]
    act(m, *tap(ESCAPE), char("\x1b"))
    closed(m, "Escape before the shell's")
    shell_run(m, console, "cd /HOME")
    m.tool("console_send", id=console, text="about\n")
    settle(m, 4)
    assert shown(m) and running(m) == 1, shell_lines(m, console)[-3:]
    assert figures(m)["Disk"] == system, (figures(m), system)
    click(m, *item(m))
    settle(m, 2)
    assert running(m) == 2, running(m)


def from_object(m):
    """A desktop object for the program keeps to the one window too, also with DESKTOP full."""
    for full in (False, False, True):
        if full:
            for _ in range(10):
                command(m, "shell")
                settle(m, 2)
        click(m, 60, 72)
        click(m, 60, 72)
        park(m)
        settle(m, 2)
        assert shown(m) and running(m) == 1, (running(m), gui_log(m)[-4:])
        click(m, *MINIMISE)
        park(m)
        assert not shown(m)


def full_disk(m):
    """A full disk is an answer, not a missing one."""
    opened(m)
    assert figures(m)["Disk"] == "0.0 MiB free", figures(m)


def not_started(m, why="could not start: "):
    """No window comes, and the bar says so. settle would stop at the GUI's own error line."""
    note = why + "/BIN/ABOUT"
    send(m, motion(*item(m)), DOWN, UP)
    for _ in range(3):
        m.step(CLOCK)
    assert text(m, NOTE_END - len(note), 0, len(note)) == note, text(m, 80, 0, 43)
    assert not shown(m) and running(m) == 0


def no_window(m):
    not_started(m, "ended without a window: ")


def no_atlas(m):
    opened(m)
    figures(m)


def fill(disk):
    """Fills disk to within a few clusters: a file of each size that fits, from the largest down. The
    home directory the GUI makes at its first boot comes first."""
    disk_tool(disk, "mkdir", "/HOME/USER")
    disk_tool(disk, "mkdir", "/HOME/USER/BIN")
    data = disk.with_name("data")
    for bits in range(24, 8, -1):
        data.write_bytes(bytes(1 << bits))
        subprocess.run([BUILD / "aevum-disk", disk, "put", data, f"/FILL{bits}"], capture_output=True)


def add_object(disk):
    """Gives the desktop one object, a program object for ABOUT, in place of those of a first boot."""
    source = disk.with_name("object")
    source.write_text("ID=about\nCLASS=program\nNAME=About\nICON=shell\nTARGET=/BIN/ABOUT\n")
    for path in ("/HOME/USER", "/HOME/USER/BIN", "/HOME/USER/DESKTOP"):
        disk_tool(disk, "mkdir", path)
    disk_tool(disk, "put", source, "/HOME/USER/DESKTOP/ABOUT.OBJ")


def disk_tool(disk, *args):
    subprocess.run([BUILD / "aevum-disk", disk, *args], check=True)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "about.img"
        home = Path(tmp) / "home.img"
        home.write_bytes(bytes(Path(IMAGE).stat().st_size))
        disk_tool(home, "format")
        for name, spoil, check in (
                ("desktop", [], desktop),
                ("missing", [("rm", "/BIN/ABOUT")], not_started),
                ("no_window", [("write", BUILD / "tst" / "args", "/BIN/ABOUT")], no_window),
                ("no_atlas", [("rm", "/SYS/ICONS/TOOLBAR.ICN")], no_atlas),
                ("full_desktop", [], full_desktop),
                ("from_shell", [], from_shell),
                ("from_object", [], from_object),
                ("full_disk", [], full_disk)):
            shutil.copyfile(IMAGE, disk)
            for args in spoil:
                disk_tool(disk, *args)
            if check == full_disk:
                fill(disk)
            elif check == from_object:
                add_object(disk)
            extra = ("--disk", f"2={home}") if check == from_shell else ()
            with Machine(BUILD / "aevum-mcp", BUILD / "kernel.c32n", disk, *extra, "--disk-volatile",
                         "--graphics", "v2") as m:
                settle(m, 8)
                check(m)
            print("PASS", name)
    print("V2 About window passed its figures and their updates, one window at a time, every way to close it,"
          " a theme change, MAIN, a missing program, a full desktop, a shell in /HOME, a desktop object, a full"
          " disk and one with no toolbar atlas")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
