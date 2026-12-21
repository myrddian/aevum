# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Exercise LIBGUI in the real desktop session from the original shell on console 3."""

from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from lisp_demos import Machine


def lines(machine, number):
    return [s for s in machine.tool("console_cells", id=number)["lines"] if s]


def expect(machine, condition):
    if not condition:
        raise RuntimeError((lines(machine, 1), lines(machine, 3)))


def pixel(machine, x, y, expected):
    rows = machine.tool("frame_read", x=x, y=y, w=1, h=1)["rows"]
    if rows != [expected]:
        raise RuntimeError((x, y, expected, rows, lines(machine, 1), lines(machine, 3)))


def shell_pane(machine):
    def send(text="", events=()):
        keys = list(events) + [0x07000000 | ord(ch) for ch in text]
        machine.tool("console_send", id=1, events=keys)
        machine.step(20_000_000)

    def motion(x, y):
        return 0x02000000 | (y << 10) | x

    def check(rows):
        panes = machine.tool("console_list")["consoles"]
        expect(machine, len(panes) == 4 and panes[-1]["id"] == 4)
        pane = panes[-1]
        expect(machine, (pane["kind"], pane["w"], pane["h"]) == ("text", 64, rows))

    # Launch from the live shared window. Its shell occupies the lower right.
    send("t")
    check(21)
    pixel(machine, 584, 56, "7e2553")
    send("run /BIN/TST/ARGV first\n")
    expect(machine, "ARGV 2 /BIN/TST/ARGV first" in lines(machine, 4))
    send("run /BIN/TST/ARGV par")
    down, up = 0x03010001, 0x03000001
    send(events=[motion(640, 368), down, motion(640, 304), up])
    check(25)
    # Quit the launcher. The console takes its space, keeps focus and finishes the draft.
    send("q", [motion(642, 22), down, up])
    check(43)
    send("tial\n")
    expect(machine, "/> run /BIN/TST/ARGV partial" in lines(machine, 4))
    expect(machine, "ARGV 2 /BIN/TST/ARGV partial" in lines(machine, 4))

    # Narrow a live draft from 64 to 32 columns. It should wrap across two rows.
    send("run /BIN/TST/ARGV first second third fo")
    send(events=[motion(512, 512), down, motion(768, 512), up])
    expect(machine, machine.tool("console_list")["consoles"][-1]["w"] == 32)
    send("urth\n")
    wrapped = "".join(lines(machine, 4))
    expect(machine, "/> run /BIN/TST/ARGV first second third fourth" in wrapped)
    expect(machine, "ARGV 5 /BIN/TST/ARGV first second third fourth" in wrapped)
    send("close\n", [0x01010043])
    expect(machine, len(machine.tool("console_list")["consoles"]) == 3)


def run(machine):
    for _ in range(3):
        machine.step(50_000_000)
    consoles = machine.tool("console_list")["consoles"]
    machine.tool("console_send", id=3, text="run /WORK/PROBE\n")
    for _ in range(4):
        machine.step(30_000_000)
        if "exit 0" in lines(machine, 3):
            break
    expect(machine, "exit 0" in lines(machine, 3))
    machine.tool("console_send", id=3, text="run /DEMO/SWATCHES\n")
    machine.step(35_000_000)
    current = machine.tool("console_list")["consoles"]
    expect(machine, [c["id"] for c in current] == [c["id"] for c in consoles])
    # The second tile starts at (560, 32). Check composed RGB, including the glyph overlay.
    pixel(machine, 584, 56, "1d2b53")
    pixel(machine, 563, 56, "000000")
    machine.tool("console_send", id=1, events=[0x02000000 | (56 << 10) | 584, 0x07000020])
    machine.step(10_000_000)
    pixel(machine, 563, 56, "fff1e8")
    pixel(machine, 584, 56, "7e2553")
    shell_pane(machine)
    expect(machine, lines(machine, 3).count("exit 0") == 2)

    # Close through the GUI. The application should observe closure and exit normally.
    machine.tool("console_send", id=3, text="run /DEMO/SWATCHES\n")
    machine.step(35_000_000)
    pixel(machine, 584, 56, "1d2b53")
    keys = [0x01010043] + [0x07000000 | ord(c) for c in "close\n"]
    machine.tool("console_send", id=1, events=keys)
    machine.step(15_000_000)
    expect(machine, lines(machine, 3).count("exit 0") == 3)

    # Kill a background client without a close call. Its mailbox disappears on task exit.
    machine.tool("console_send", id=3, text="run /DEMO/SWATCHES &\n")
    machine.step(35_000_000)
    pixel(machine, 584, 56, "1d2b53")
    started = next(line for line in lines(machine, 3) if re.fullmatch(r"task \d+ started", line))
    task = started.split()[1]
    machine.tool("console_send", id=3, text=f"kill {task}\n")
    machine.step(40_000_000)
    expect(machine, f"killed task {task}" in lines(machine, 3))
    expect(machine, lines(machine, 1)[-2:] == ["GUI close 1", "GUI focus 0"])

    machine.tool("console_send", id=3, text="run /WORK/PROBE patch\n")
    machine.step(35_000_000)
    pixel(machine, 514, 36, "1d2b53")
    pixel(machine, 515, 36, "ff004d")
    pixel(machine, 519, 37, "ff004d")
    pixel(machine, 520, 37, "1d2b53")
    pixel(machine, 575, 63, "29adff")
    machine.tool("console_send", id=1, events=keys)
    machine.step(15_000_000)

    # An explicitly detached console is independent of the client and the pixel path.
    machine.tool("console_send", id=3, text="run /WORK/PROBE detach\n")
    machine.step(35_000_000)
    expect(machine, lines(machine, 3)[-2:] == ["exit 0", "/>"])
    expect(machine, "/>" in lines(machine, 4))
    machine.tool("console_send", id=1, events=keys)
    machine.step(12_000_000)
    expect(machine, len(machine.tool("console_list")["consoles"]) == 3)


F9 = 0x01010042


def kit_window(machine):
    """A resizable window from MAIN: it opens on DESKTOP, at (256, 144) behind the desktop's shell,
    400 x 320 with its title, unless the GUI refuses it, which leaves MAIN shown. Each resize event
    is answered with gui_resize and an image in 12. A
    client that ignores the close box's request keeps its window through a second press soon
    after, and has it closed by a press three seconds or more after the request."""
    def gui(events):
        machine.tool("console_send", id=1, events=events)
        machine.step(20_000_000)

    def motion(x, y):
        return 0x02000000 | (y << 10) | x

    def drag(start, end):
        gui([motion(*start), 0x03010001, motion(*end), 0x03000001])

    def resizes():
        return [line for line in lines(machine, 3) if line.startswith("RESIZE")]

    expect(machine, not any("GUI frame DESKTOP" in line for line in lines(machine, 1)))
    machine.tool("console_send", id=3, text="run /WORK/PROBE kitrefused\n")
    machine.step(30_000_000)
    expect(machine, "KIT REFUSED 1" in lines(machine, 3) and lines(machine, 3)[-2:] == ["exit 0", "/>"])
    expect(machine, not any("GUI frame DESKTOP" in line for line in lines(machine, 1)))
    machine.tool("console_send", id=3, text="run /WORK/PROBE kit\n")
    machine.step(45_000_000)
    expect(machine, "KIT READY" in lines(machine, 3) and "GUI frame DESKTOP" in lines(machine, 1))
    pixel(machine, 256 + 390, 160 + 290, "ff004d")
    # Grow by [#] (96 to 72 pixels from the right edge): 520 x 416, a body of 520 x 400.
    drag((570, 152), (690, 248))
    expect(machine, resizes() == ["RESIZE 520 400 0"])
    pixel(machine, 256 + 510, 160 + 390, "29adff")
    # Move it down without a resize, then shrink past the minimum, 320 x 200 rounded up to cells.
    drag((300, 152), (300, 312))
    drag((690, 312), (300, 20))
    expect(machine, resizes() == ["RESIZE 520 400 0", "RESIZE 320 208 0"])
    # [+] then [=]: the zoomed body and back.
    gui([motion(540, 312), 0x03010001, 0x03000001])
    # RESIZE acknowledges the new surface before the first full-size publication.
    for _ in range(6):
        if machine.tool("frame_read", x=1000, y=650, w=1, h=1)["rows"] == ["29adff"]:
            break
        machine.step(5_000_000)
    pixel(machine, 1000, 650, "29adff")
    gui([motion(988, 24), 0x03010001, 0x03000001])
    expect(machine, resizes()[2:] == ["RESIZE 1024 688 0", "RESIZE 320 208 0"])
    # Two replacements in a row on MAIN, where no desktop frame runs between them, then one on
    # DESKTOP: the window must still hold a single texture, the old ones released.
    gui([F9])
    machine.tool("console_send", id=3, text="d")
    machine.step(20_000_000)
    gui([F9])
    machine.tool("console_send", id=3, text="d")
    machine.step(20_000_000)
    surfaces = [line for line in lines(machine, 1) if line.startswith("GUI surface")]
    expect(machine, lines(machine, 3).count("TWICE 0 0") == 2 and surfaces[-2:] == [surfaces[-1]] * 2)
    expect(machine, surfaces[-1].endswith(" 1"))
    # The close box asks the client, which ignores the request and presents nothing: the window
    # stays, and stays through a second press 1.25 s later. A press three seconds or more after
    # the request, still with no image presented, closes it.
    closes = len([line for line in lines(machine, 1) if line.startswith("GUI close")])
    for _ in range(2):
        gui([motion(564, 312), 0x03010001, 0x03000001])
        expect(machine, len([line for line in lines(machine, 1) if line.startswith("GUI close")]) == closes)
        expect(machine, "exit 0" not in lines(machine, 3)[-2:])
    machine.step(32_000_000)
    gui([motion(564, 312), 0x03010001, 0x03000001])
    machine.step(15_000_000)
    expect(machine, lines(machine, 3)[-2:] == ["exit 0", "/>"])


BURST = "abcdefghijklmnopqrstuvwxyz0123"


def backlog(machine):
    """Thirty characters while the client sleeps, more than its port of eight holds, then F10,
    which takes the keyboard to the command line: all of them reach it in order once it drains the
    port, after the focus it gained on opening and before the focus it lost to F10."""
    machine.tool("console_send", id=3, text="run /WORK/PROBE backlog\n")
    for _ in range(10):
        machine.step(10_000_000)
        if "BACKLOG READY" in lines(machine, 3):
            break
    expect(machine, "BACKLOG READY" in lines(machine, 3))
    machine.tool("console_send", id=1, events=[0x07000000 | ord(c) for c in BURST] + [0x01010043])
    for _ in range(40):
        machine.step(10_000_000)
        if any(line.startswith("BACKLOG ") and line != "BACKLOG READY" for line in lines(machine, 3)):
            break
    got = [line for line in lines(machine, 3) if line.startswith("BACKLOG ") and line != "BACKLOG READY"]
    expect(machine, got and got[-1] == "BACKLOG +" + BURST + "-")
    machine.step(20_000_000)


def full_backlog(machine):
    """A resizable window whose client sleeps through ninety characters, more than its port and
    backlog hold, and then a press of its close box, whose request finds the backlog full: the
    window stays and the client never sees that request. Once the client has drained its input and
    presented, a second press asks it, and it closes."""
    machine.tool("console_send", id=3, text="run /WORK/PROBE stall\n")
    for _ in range(10):
        machine.step(10_000_000)
        if "STALL READY" in lines(machine, 3):
            break
    expect(machine, "STALL READY" in lines(machine, 3))
    closes = len([line for line in lines(machine, 1) if line.startswith("GUI close")])
    press = [0x02000000 | (152 << 10) | 644, 0x03010001, 0x03000001]
    machine.tool("console_send", id=1, events=[0x07000000 | ord("x")] * 90 + press)
    machine.step(4_000_000)
    expect(machine, len([line for line in lines(machine, 1) if line.startswith("GUI close")]) == closes)
    for _ in range(10):
        machine.step(10_000_000)
        if any(line.startswith("STALL DRAINED") for line in lines(machine, 3)):
            break
    drained = [line for line in lines(machine, 3) if line.startswith("STALL DRAINED")]
    expect(machine, drained and not drained[-1].endswith("EARLY") and int(drained[-1].split()[2]) < 90)
    machine.step(10_000_000)
    machine.tool("console_send", id=1, events=press)
    machine.step(20_000_000)
    expect(machine, lines(machine, 3)[-3:] == ["STALL CLOSE", "exit 0", "/>"])


def wake_checks(machine):
    """gui_receive and gui_wake: a thread's wake, a waiting wake, then a key ends the wait."""
    machine.tool("console_send", id=3, text="run /WORK/WAKE\n")
    machine.step(30_000_000)
    expect(machine, "WAKE KEY" in lines(machine, 3))
    machine.tool("console_send", id=1, events=[0x01010004, 0x01000004])
    machine.step(15_000_000)
    expect(machine, lines(machine, 3)[-2:] == ["exit 0", "/>"])


def draw_checks(machine):
    """Draw lists (type 17): the probe's refusals of foreign ranges, long lists and other windows."""
    machine.tool("console_send", id=3, text="run /WORK/PROBE draw\n")
    machine.step(35_000_000)
    expect(machine, lines(machine, 3)[-2:] == ["exit 0", "/>"])


with tempfile.TemporaryDirectory() as directory:
    image = str(Path(directory) / "gui.img")
    for graphics in ("v1", "v2"):
        shutil.copyfile("build/gui-v2.img" if graphics == "v2" else "build/gui-v1.img", image)
        subprocess.run(["build/cons32-disk", image, "put", "build/gui-probe", "/WORK/PROBE"], check=True)
        subprocess.run(["build/cons32-disk", image, "put", "build/wake-probe", "/WORK/WAKE"], check=True)
        with Machine("build/cons32-mcp", "build/kernel.c32n", image,
                     "--graphics", "emulator_2" if graphics == "v2" else "emulator_1", "--disk-volatile") as machine:
            run(machine)
            backlog(machine)
            wake_checks(machine)
            if graphics == "v2":
                kit_window(machine)
                full_backlog(machine)
                draw_checks(machine)
            print(f"LIBGUI {graphics} shared pages, consoles, resize, input and cleanup passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
