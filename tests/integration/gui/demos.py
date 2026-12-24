# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Launch the bundled demos in turn from one ordinary V2 desktop session."""

import subprocess
import tempfile
from hashlib import sha256
from pathlib import Path

import desk_shell
from cell_text import screen_line
from lisp_demos import Machine


SHELL = 4  # DESKTOP's shell console, found at boot (boot_shell)


def boot_shell(machine):
    """DESKTOP's shell console, once it shows SHELL's prompt (desk_shell.py)."""
    return desk_shell.boot_shell(machine.tool, lambda: machine.step(25_000_000))


def until(machine, check, tries=12):
    """Steps until check() holds: typing reaches the shell's TERM window through the GUI, whose
    drawing of that window can delay it."""
    for _ in range(tries):
        if check():
            return
        machine.step(15_000_000)


def lines(machine, console):
    return [line for line in machine.tool("console_cells", id=console)["lines"] if line]


def command(machine, text):
    for char in text + "\n":
        machine.tool("input_push", word=0x07000000 | ord(char))


def desktop(machine, tries=12):
    """The desktop is back: its bar, art and the shell window's title. The shell is a TERM window,
    so the desktop may take a few frames to come back whole."""
    for _ in range(tries):
        try:
            return desktop_shown(machine)
        except AssertionError:
            machine.step(20_000_000)
    desktop_shown(machine)


def desktop_shown(machine):
    assert machine.tool("video_inspect")["width"] == 1024, lines(machine, 1)
    # A stale 640-wide page can be scanned out at 1024 after graphics close.
    for x, y, expected in ((0, 0, "aebbc9"), (23, 170, "422969"), (0, 552, "12152e")):
        pixel = machine.tool("frame_read", x=x, y=y, w=1, h=1)["rows"][0]
        assert pixel == expected, (x, y, pixel, lines(machine, 1))
    title = screen_line(machine.tool, 21, 6, 54)  # the shell window's title strip, up to its buttons
    assert title.strip() == "SHELL", title


def picture(machine):
    """The SHA-256 of the 640 x 480 screen's colours, in blocks of 64 x 64."""
    rgb = sha256()
    for y in range(0, 480, 64):
        for x in range(0, 640, 64):
            rows = machine.tool("frame_read", x=x, y=y, w=64, h=min(64, 480 - y))["rows"]
            rgb.update(bytes.fromhex("".join(rows)))
    return rgb.hexdigest()


def await_picture(machine, expected, what):
    until(machine, lambda: machine.tool("video_inspect")["width"] == 640 and picture(machine) == expected, tries=30)
    assert picture(machine) == expected, (what, picture(machine), lines(machine, SHELL))


# The 3D maze's winning route as LIBGFX first drew it: before the first move, and after 32 moves and
# after 4, which leave different markers on the double-buffered map.
MAZE_START = "e65f01420a4c092fd44f01020833ee242ee91f672ba9359113cde7d41a061a2d"
MAZE_ROUTES = (("32 moves", "3aecdd3b11b3bf1c48c32080b46d69c483fc372aadb2144d91f5c05000e2ec1f"),
               ("4 moves", "a2473039bd0bd4795d1f693b01d2aa19c2c391aa3c52d899e54280cfb1108d07"))


def listener(machine, tail):
    """Waits until the shell window ends with these lines."""
    until(machine, lambda: lines(machine, SHELL)[-len(tail):] == tail, tries=20)
    assert lines(machine, SHELL)[-len(tail):] == tail, lines(machine, SHELL)


def lisp_menu(machine, choice):
    command(machine, "run maze")
    until(machine, lambda: "Native Lisp demos" in lines(machine, SHELL)[-9:], tries=20)
    assert "Native Lisp demos" in lines(machine, SHELL)[-9:], lines(machine, SHELL)
    machine.tool("input_push", word=0x07000000 | ord(choice))


def maze(machine):
    lisp_menu(machine, "2")
    for what, route in MAZE_ROUTES:
        await_picture(machine, MAZE_START, "the maze before " + what)
        machine.tool("input_push", word=0x07000020)
        await_picture(machine, route, "the maze after " + what)
        machine.tool("input_push", word=0x07000071)
        machine.step(45_000_000)
        desktop(machine)
        listener(machine, ["LISP>"])
        if what == "32 moves":
            command(machine, "(+ 20 22)")
            listener(machine, ["42", "LISP>"])
            # The same listener takes the display again, with a stride of 8.
            command(machine, "(mz3-winner 8)")
    command(machine, ":quit")
    listener(machine, ["exit 0", "/>"])
    print("The 3D maze returned to a live desktop listener and shell")


def pixel(machine, x, y):
    return machine.tool("frame_read", x=x, y=y, w=1, h=1)["rows"][0]


def star(machine):
    """Star Seeker and GFXDESK, whose scenes are drawn into the one raster, give the desktop back."""
    lisp_menu(machine, "3")
    until(machine, lambda: machine.tool("video_inspect")["width"] == 640 and
          pixel(machine, 96, 122) == "80eed0", tries=30)
    assert pixel(machine, 96, 122) == "80eed0", lines(machine, SHELL)
    machine.tool("input_push", word=0x07000071)
    desktop(machine)
    listener(machine, ["LISP>"])
    command(machine, ":quit")
    listener(machine, ["exit 0", "/>"])
    command(machine, "run gfxdesk")
    until(machine, lambda: pixel(machine, 900, 600) == "9191aa")
    assert (pixel(machine, 900, 600), pixel(machine, 424, 352)) == ("9191aa", "f0d040"), lines(machine, SHELL)
    machine.tool("input_push", word=0x07000071)
    desktop(machine)
    listener(machine, ["exit 0", "/>"])
    print("Star Seeker and GFXDESK returned to the desktop")


def workers(machine):
    """The graphics and sound workers, from the desktop: sound plays, and av-stop closes both."""
    lisp_menu(machine, "4")
    until(machine, lambda: machine.tool("video_inspect")["width"] == 640, tries=20)
    assert machine.tool("video_inspect")["width"] == 640, lines(machine, SHELL)
    until(machine, lambda: machine.tool("sound_measure", clocks=1_600_000)["nonsilent_frames"] > 0)
    assert machine.tool("sound_measure", clocks=1_600_000)["nonsilent_frames"] > 0
    command(machine, "(av-stop)")
    until(machine, lambda: "(:GRAPHICS-CLOSED :SOUND-CLOSED)" in lines(machine, SHELL), tries=20)
    assert "(:GRAPHICS-CLOSED :SOUND-CLOSED)" in lines(machine, SHELL), lines(machine, SHELL)
    desktop(machine)
    command(machine, ":quit")
    listener(machine, ["exit 0", "/>"])
    print("The Lisp workers played, closed and returned to the desktop")


def rotation(machine):
    # Transfers alone can increase frame_published. Count visible flips over
    # a complete 256-step rotation instead, sampling once per video refresh.
    # The mesh must keep flipping. How many refreshes it misses depends on when
    # the demo starts, so the rate is printed, not checked.
    before = machine.tool("video_inspect")
    last = before["v2"]["raster_front"]
    flips = held = 0
    for i in range(256):
        machine.step(266_667 if i % 3 != 2 else 266_666)
        video = machine.tool("video_inspect")
        flipped = video["v2"]["raster_front"] != last
        flips += flipped
        held = 0 if flipped else held + 1
        assert held < 30, ("the mesh stopped", i, video)
        last = video["v2"]["raster_front"]
    assert video["frame"] - before["frame"] == 256
    print("COPBLIT filled mesh:", flips, "flips in 256 refreshes")


def show(machine, name):
    command(machine, "run " + name)
    for _ in range(12):
        machine.step(18_000_000)
        video = machine.tool("video_inspect")
        if video["width"] == 640:
            break
    assert video["width"] == 640, (name, lines(machine, SHELL))
    # The mode switch precedes asset and audio uploads. Wait for actual animation.
    first = video["v2"]["frame_published"]
    for _ in range(24):
        machine.step(10_000_000)
        video = machine.tool("video_inspect")
        if video["v2"]["frame_published"] >= first + 3:
            break
    assert video["width"] == 640 and video["v2"]["frame_published"] >= first + 3, name
    if name in ("copblit", "copblit2"):
        for x, y, colour in ((0, 0, "16102e"), (23, 27, "bbaddd"), (0, 152, "fdc799")):
            pixel = machine.tool("frame_read", x=x, y=y, w=1, h=1)["rows"][0]
            assert pixel == colour, (name, x, y, pixel)
    if name == "copblit":
        rotation(machine)
    if name in ("tunnel", "flux2"):
        # Both use the same binary. Only the polar tunnel has a 64-line index-zero border.
        for y in (16, 432):
            row = machine.tool("frame_read", layer="raster", x=100, y=y, w=64, h=1)["rows"][0]
            assert (row == "00" * 64) == (name == "tunnel"), (name, row)
        center = machine.tool("frame_read", layer="raster", x=100, y=210, w=64, h=1)["rows"][0]
        assert (max(bytes.fromhex(center)) > 15) == (name == "tunnel"), name
    machine.tool("input_push", word=0x07000071)
    desktop(machine)
    assert lines(machine, SHELL)[-2:] == ["exit 0", "/>"], (name, lines(machine, SHELL))
    print("V2 desktop demo:", name, "presented and returned to the shell")


def help_page(name):
    """The lines of /SYS/HELP/name on default.img."""
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / name
        subprocess.run(["build/aevum-disk", "build/default.img", "get", "/SYS/HELP/" + name, str(out)], check=True)
        return out.read_text().splitlines()


def main():
    with Machine("build/aevum-mcp", "build/kernel.c32n", "build/default.img",
                 "--graphics", "v2", "--disk-volatile") as m:
        global SHELL
        for _ in range(3):
            m.step(50_000_000)
        SHELL = boot_shell(m)
        command(m, "help demos")
        for _ in range(20):
            m.step(20_000_000)
            guide = lines(m, SHELL)
            if guide[-1:] == ["/>"] and len(guide) > 2:
                break
        # The guide is longer than the 67 x 20 shell window shows: its first lines scroll out, so the
        # screen shows its end and the page on the disk lists every demo.
        assert guide[-2:] == ["Type more /DEMO/README.TXT for the full list.", "/>"], guide
        page = help_page("DEMOS.TXT")
        for demo in ("liquid", "flux2", "tunnel", "duel", "afterglow", "copblit", "copblit2"):
            assert any(line.startswith("run " + demo + " ") for line in page), page
            show(m, demo)
        maze(m)
        star(m)
        workers(m)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
