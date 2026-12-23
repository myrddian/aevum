# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""DESKTOP while video memory or the kernel's ports are short, on V2 (window_limit.py has the limit and the
first shortage). A window that cannot be served leaves a smaller one below it alone. Another frame and a
full-screen program come and go, a window grows and shrinks, and every window is then as it was. A window
uncovered while another is dragged is drawn before that is let go. A program that finds no port left for
its window is reported in the bar, whichever it is and whatever the bar shows."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from desk_shell import boot_shell  # noqa: E402
from lisp_demos import Machine  # noqa: E402
from compact_bench import CLOCK, DOWN, IMAGE, UP, keys, motion, pixels, send, settle  # noqa: E402
from menus import F9, F10, click, command, gui_log, park, tap, text  # noqa: E402
from window_limit import (STRIP, TITLE_Y, W, alive, fill, note, pictures, starved_desktop,  # noqa: E402
                          tapped, terms)

BUILD = Path("build")
GUI_PORTS = 2  # gui.v1 and the desktop's
NO_ROOM = "No room for another window. Close one first"
# The left edge of DESKTOP's boot shell, 560 x 352, where the tests move it: a part shows right of the large windows.
SHELL_X = 464
SMALL_CLOSE = (692, 248)  # the close box of a shell opened over the full desktop
PIXEL_ICON, MUSIC_ICON = (60, 228), (60, 308)
KEY_Q = 0x14
OTHER = "not found: nothing"


def screen(m):
    """The windows' area, from under the bar to the taskbar, right of the desktop's icons."""
    return [pixels(m, x, y, 64, 64) for y in range(64, 704, 64) for x in range(128, 1024, 64)]


def shell_part(m):
    return b"".join(pixels(m, 960, y, 56, 64) for y in range(112, 432, 64))


def shell_aside(m):
    """Moves the boot shell to the right edge."""
    send(m, motion(144 + 300, 104), DOWN)
    settle(m, 1)
    send(m, motion(SHELL_X + 300, 104))
    settle(m, 1)
    send(m, UP)
    settle(m, 1)
    park(m)


def small_below(m):
    """The lowest large window goes without, and the small shell under it, whose picture would not be
    enough, keeps its own through every change of the layout."""
    console = boot_shell(m.tool, lambda: settle(m, 1))
    shell_aside(m)
    count = starved_desktop(m, console)
    assert pictures(m, "dropped") == [count + 1, 2], gui_log(m)[-12:]
    part = shell_part(m)
    assert len(set(part)) > 1, "the shell does not show"
    for _ in range(2):
        tapped(m, count + 2, count + 1)  # minimises the front window, then shows it again
    # Its own picture is given up to nobody, so only the starved window's place is asked for again.
    assert 1 not in pictures(m, "dropped"), gui_log(m)[-12:]
    assert shell_part(m) == part, "the shell was drawn again"
    alive(m)


def frames(m):
    """F9 to MAIN, which needs a picture for its tile, and back, then a full-screen program."""
    console = boot_shell(m.tool, lambda: settle(m, 1))
    starved_desktop(m, console)
    settle(m, 2)
    before = screen(m)
    for line in ("help", "ps"):
        send(m, *tap(F9))
        settle(m, 3)
        assert len(pictures(m, "dropped")) > len(pictures(m, "back")), gui_log(m)[-12:]
        send(m, *tap(F9))
        settle(m, 4)
        park(m)
        assert screen(m) == before, "a window is not as it was before MAIN"
        alive(m, line)
        before = screen(m)
    print("PASS frame_and_back")
    m.tool("console_send", id=console, text="/DEMO/AFTERGLOW\n")
    borrowed(m)
    settle(m, 8)
    park(m)
    assert screen(m) == before, "a window is not as it was before the full-screen program"
    alive(m, "help")


def resized(m):
    """The front window grows to the whole desktop, which takes the pictures of others, and back."""
    console = boot_shell(m.tool, lambda: settle(m, 1))
    count = fill(m, console)
    before = screen(m)
    click(m, STRIP * (count - 1) + W - 36, TITLE_Y)
    settle(m, 3)
    assert pictures(m, "dropped") and not pictures(m, "back"), gui_log(m)[-12:]
    click(m, 1024 - 36, 24)
    settle(m, 3)
    park(m)
    assert screen(m) == before, "a window is not as it was before the resize"
    alive(m)


def borrowed(m):
    """Lets the full-screen program take the display and quits it."""
    for _ in range(20):
        m.step(CLOCK)
        if m.tool("video_inspect")["width"] != 1024:
            break
    else:
        raise AssertionError("the program did not take the display")
    m.step(2 * CLOCK)
    send(m, 0x01010000 | KEY_Q, *keys("q"), 0x01000000 | KEY_Q)
    for _ in range(20):
        m.step(CLOCK // 2)
        if m.tool("video_inspect")["width"] == 1024:
            return
    raise AssertionError("the program did not give the display back")


def uncovered(m):
    """A small window takes the picture of the boot shell, which the large ones cover. Once all but one
    are closed there is room again, and the shell is drawn while that one is still held."""
    console = boot_shell(m.tool, lambda: settle(m, 1))
    count = fill(m, console)
    command(m, "shell")
    settle(m, 3)
    assert pictures(m, "dropped") == [1], gui_log(m)[-12:]
    for x, y in [SMALL_CLOSE] + [(STRIP * i + W - 12, TITLE_Y) for i in reversed(range(1, count))]:
        click(m, x, y)
        settle(m, 2)
    assert not pictures(m, "back"), gui_log(m)[-12:]
    send(m, motion(300, TITLE_Y), DOWN)
    settle(m, 1)
    send(m, motion(524, TITLE_Y))
    settle(m, 2)
    held = pixels(m, 152, 112, 64, 64)
    assert pictures(m, "back") == [1] and len(set(held)) > 1, gui_log(m)[-12:]
    send(m, UP)
    settle(m, 1)
    park(m)
    assert pictures(m, "dropped") == [1] and pixels(m, 152, 112, 64, 64) == held, gui_log(m)[-12:]


def tasks(m):
    return [t["name"] for t in m.tool("task_list")["tasks"]]


def one_port_left(m, console):
    """Leaves one kernel port, the rest held by a program, as the desktop runs out of windows before the
    ports do. The program gets every port that is not known to be in use, so one that leaked is noticed."""
    m.tool("console_send", id=console, text="/WORK/PORTS &\n")
    settle(m, 3)
    held = [line for line in m.tool("console_cells", id=console)["lines"] if "HELD" in line]
    words = held[0][held[0].index("HELD"):].split()
    used = GUI_PORTS + tasks(m).count("OBJSERV") + terms(m)
    assert int(words[1]) == int(words[3]) - used - 1, (held, used, tasks(m))


def ports(m):
    """Consoles in two tiled frames and a program take every port but one. MUSIC needs two, and Pixel
    takes the last. Each program after that is reported, though the bar shows something else."""
    console = boot_shell(m.tool, lambda: settle(m, 1))
    send(m, *tap(F9))
    settle(m, 2)
    for line in ("split", "split", "split", "frame TWO", "split", "split", "split"):
        command(m, line)
        settle(m, 3)
    send(m, *tap(F9))
    settle(m, 2)
    one_port_left(m, console)
    for icon, message in ((MUSIC_ICON, NO_ROOM), (PIXEL_ICON, None), (PIXEL_ICON, NO_ROOM)):
        command(m, "nothing")
        note(m, OTHER)
        click(m, *icon)
        park(m)
        settle(m, 3)
        if message:
            note(m, message)
        assert tasks(m).count("PIXEL") == (icon == PIXEL_ICON), tasks(m)
    command(m, "nothing")
    command(m, "about")
    settle(m, 2)
    note(m, NO_ROOM)


def run(disk):
    for check in (small_below, frames, resized, uncovered, ports):
        if len(sys.argv) > 1 and check.__name__ not in sys.argv[1:]:
            continue
        with Machine(BUILD / "aevum-mcp", BUILD / "kernel.c32n", disk, "--disk-volatile",
                     "--graphics", "v2") as m:
            settle(m, 8)
            check(m)
        print("PASS", check.__name__)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        disk = Path(tmp) / "room.img"
        shutil.copyfile(IMAGE, disk)
        subprocess.run([BUILD / "aevum-disk", disk, "put", BUILD / "port-probe", "/WORK/PORTS"], check=True)
        run(disk)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
