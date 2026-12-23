# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""DESKTOP's window limit and its video memory, on V2. Twelve windows open and the next is refused with a
message; each has a labelled taskbar button that reaches it. Large windows then use the video memory up.
A window is refused once those that show need all of it. A minimised one gives its picture up to another
and is drawn again when restored. That takes the picture of the lowest window that shows: the bar says
so, the rest of the desktop goes on, and the window is drawn again by itself once another closes."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from desk_shell import boot_shell  # noqa: E402
from lisp_demos import Machine  # noqa: E402
from compact_bench import CLOCK, DOWN, IMAGE, UP, keys, motion, pixels, send, settle  # noqa: E402
from menus import F9, click, command, gui_log, park, tap, text  # noqa: E402

BUILD = Path("build")
LIMIT = 12
NOTE_END = 123
TASK_ROW, TASK_FIRST = 47, 16
# A large window. Fewer than LIMIT of them fit in the video memory the desktop leaves.
W, H = 800, 640
TITLE_Y = 72
STRIP = 16


def note(m, message):
    assert text(m, NOTE_END - len(message), 0, len(message)) == message, text(m, 60, 0, 64)


def button(count, i):
    """The middle of taskbar button i of count, in pixels, and its label's first cell."""
    width = min(18, (128 - TASK_FIRST) // count)
    col = TASK_FIRST + i * width
    return 8 * col + 4 * width, col + 3


def tapped(m, count, i):
    click(m, button(count, i)[0], 16 * TASK_ROW + 8)
    park(m)


def terms(m):
    return [t["name"] for t in m.tool("task_list")["tasks"]].count("TERM")


def focused(m):
    return [line for line in gui_log(m) if line.startswith("GUI focus ")][-1]


def limit(m):
    """The limit opens, the next is refused, and every button names and focuses a window of its own. MAIN's
    shell is closed first: with it the windows can take the kernel's last port, and the next one would then
    be refused for that before the desktop counts it."""
    boot_shell(m.tool, lambda: settle(m, 1))
    send(m, *tap(F9))
    settle(m, 2)
    command(m, "close")
    settle(m, 1)
    send(m, *tap(F9))
    settle(m, 2)
    assert terms(m) == 1, m.tool("task_list")["tasks"]
    for _ in range(LIMIT - 1):
        command(m, "shell")
        settle(m, 2)
    count = terms(m)
    windows = set()
    for i in range(LIMIT):
        assert text(m, button(LIMIT, i)[1], TASK_ROW, 5) == "SHELL", text(m, 0, TASK_ROW, 128)
        tapped(m, LIMIT, i)
        windows.add(focused(m))
    assert len(windows) == LIMIT, windows
    command(m, "shell")
    settle(m, 2)
    note(m, "Close a window first")
    assert terms(m) == count, terms(m)


def pictures(m, what):
    """The slots whose pictures were dropped, or came back, in order."""
    return [int(line.split()[2]) for line in gui_log(m)
            if line.startswith("GUI picture ") and line.endswith(what)]


def focuses(m):
    return len([line for line in gui_log(m) if line.startswith("GUI focus ")])


def large(m, console, place):
    """Opens large window number place and moves it so that a strip of each one below shows to its left.
    Returns whether it opened."""
    before = focuses(m)
    m.tool("console_send", id=console, text=f"/BIN/TERM --size {W}x{H} &\n")
    settle(m, 4)
    if focuses(m) == before:
        return False
    # Where the cascade puts it, with the shell and those before it open.
    left = min(144 + 112 * ((place + 1) % 4), 1024 - W)
    send(m, motion(left + 300, TITLE_Y), DOWN)
    settle(m, 1)
    send(m, motion(STRIP * place + 300, TITLE_Y))
    settle(m, 1)
    send(m, UP)
    settle(m, 1)
    park(m)
    return True


def strip(m, place):
    """What shows of the window at place under the next one, below its title and beside its text."""
    return b"".join(pixels(m, STRIP * place, y, STRIP, 32) for y in (88, 120))


def alive(m, line="help"):
    """The pointer moves and what the front window prints for line shows."""
    park(m)
    away = pixels(m, 500, 724, 24, 16)
    send(m, motion(504, 726))
    settle(m, 1)
    assert pixels(m, 500, 724, 24, 16) != away, "the pointer stopped"
    park(m)
    before = [pixels(m, 320, y, 64, 64) for y in (88, 152)]
    send(m, *keys(line + "\n"))
    settle(m, 2)
    assert [pixels(m, 320, y, 64, 64) for y in (88, 152)] != before, "typing does not show"


def body(m, place):
    """The text of the window at place, in front: the rows at its top."""
    return b"".join(pixels(m, STRIP * place + x, 88, 64, 48) for x in range(0, 448, 64))


def fill(m, console):
    """Large windows until one is refused. Returns how many opened."""
    count = 0
    while count < LIMIT and large(m, console, count):
        count += 1
    assert 3 < count < LIMIT - 2, count
    return count


def shortage(m):
    """MAIN's pane has slot 0, the shell 1 and large window n slot n + 2, button n + 1 on the taskbar."""
    console = boot_shell(m.tool, lambda: settle(m, 1))
    count = fill(m, console)
    note(m, "Close or minimise a window first")
    assert terms(m) == count + 2, terms(m)
    # The covered shell's picture would not have made room, so the refused window did not take it.
    assert not pictures(m, "dropped"), gui_log(m)[-12:]
    alive(m)
    print("PASS refused_when_all_show")
    first = strip(m, 0)
    assert len(set(first)) > 1, "no text in the first window's strip"
    front = body(m, count - 1)
    tapped(m, count + 1, count)
    assert body(m, count - 1) != front, "the front window did not minimise"
    assert large(m, console, count), text(m, 60, 0, 64)
    assert pictures(m, "dropped") == [count + 1], gui_log(m)[-12:]
    assert strip(m, 0) == first, "a window that shows lost its picture to one that opened"
    print("PASS minimised_gives_way")
    tapped(m, count + 2, count)
    settle(m, 1)
    assert body(m, count - 1) == front, "the restored window is not drawn as it was"
    print("PASS restored_is_drawn_again")
    starved(m, count, first)


def starved(m, count, first):
    """The restored window took the picture of the lowest that shows, and only that: it goes without until
    a window closes."""
    note(m, "No video memory for every window. Close or minimise one")
    assert pictures(m, "dropped") == [count + 1, 2] and pictures(m, "back") == [count + 1], gui_log(m)[-12:]
    assert len(set(strip(m, 0))) == 1, "the starved window does not show a plain body"
    alive(m, "ps")
    assert len(pictures(m, "dropped")) == 2, gui_log(m)[-12:]
    print("PASS starved_desktop_lives")
    click(m, STRIP * (count - 1) + W - 12, TITLE_Y)
    settle(m, 3)
    park(m)
    assert pictures(m, "back")[-1] == 2, gui_log(m)[-12:]
    assert strip(m, 0) == first, "the starved window did not come back as it was"
    print("PASS starved_window_returns")


def starved_desktop(m, console):
    """Fills DESKTOP, then opens one more large window while the front one is minimised, and shows that
    again: the lowest large window goes without. Returns how many were open before."""
    count = fill(m, console)
    tapped(m, count + 1, count)
    assert large(m, console, count), text(m, 60, 0, 64)
    tapped(m, count + 2, count)
    settle(m, 1)
    return count


def main():
    for check in (limit, shortage):
        with Machine(BUILD / "aevum-mcp", BUILD / "kernel.c32n", Path(IMAGE), "--disk-volatile",
                     "--graphics", "v2") as m:
            settle(m, 8)
            check(m)
        print("PASS", check.__name__)
    print(f"V2 DESKTOP opened {LIMIT} windows and refused the next, and with too little video memory for"
          " its windows it refused one, took back pictures and drew them again")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
