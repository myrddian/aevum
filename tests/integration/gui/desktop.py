# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Exercise the V2 desktop through console 1 and inspect actual composed output."""

import filecmp
import os

from cell_text import screen_line
from create_screen import motion
from demos import desktop
from lisp_demos import Machine

F9, F10, F11 = 0x01010042, 0x01010043, 0x01010044
DOWN, UP = 0x03010001, 0x03000001


def run(m):
    def send(*events, text="", clocks=10_000_000):
        words = list(events) + [0x07000000 | ord(c) for c in text]
        m.tool("console_send", id=1, events=words)
        m.step(clocks)

    def click(x, y):
        send(motion(x, y), DOWN, UP)

    def lines(console):
        return [s for s in m.tool("console_cells", id=console)["lines"] if s]

    def size(number):
        consoles = m.tool("console_list")["consoles"]
        return next(((c["w"], c["h"]) for c in consoles if c["id"] == number), None)

    def title(x, y, cols, expected):
        """The window at x, y, cols cells wide, shows expected in its title strip, left of its buttons."""
        strip = screen_line(m.tool, x // 8 + 3, y // 16, cols - 15)
        assert strip.strip() == expected, (x, y, expected, strip, lines(1))

    def tiled(expected):
        """The tiled pane under the bar has expected at the start of its title."""
        strip = screen_line(m.tool, 0, 1, 40)
        assert strip.strip() == expected, (expected, strip, lines(1))

    def pixel(x, y, colour):
        actual = m.tool("frame_read", x=x, y=y, w=1, h=1)["rows"][0]
        assert actual == colour, (x, y, colour, actual, lines(1))

    for _ in range(3):
        m.step(50_000_000)
    # No user input before these assertions. Check both the kernel session and scanout.
    log = lines(1)
    assert "boot: launching /BIN/GUI" in log and "GUI theme FRIENDLY" in log, log
    assert "GUI frame DESKTOP" in log, log
    assert lines(4)[-1:] == ["/>"], lines(4)
    desktop(m)
    assert size(3) == (128, 46) and size(4) == (68, 20)
    title(144, 96, 70, "SHELL")
    send(text="run /DEMO/SWATCHES\n", clocks=35_000_000)
    title(256, 144, 24, "Swatches")
    pixel(328, 184, "1d2b53")
    send(motion(328, 184), text=" ")
    pixel(307, 184, "fff1e8")
    pixel(316, 172, "7e2553")  # in the same swatch, clear of the arrow, which V2 draws in the raster

    # Swatches opens a second console through LIBGUI.
    send(text="t")
    assert size(5) == (68, 20)
    title(368, 192, 70, "SHELL")
    pixel(376, 280, "1d2b53")
    # A click on an exposed area raises the client. Drag it over the console.
    click(328, 184)
    pixel(376, 280, "00e436")
    send(motion(272, 152), DOWN, motion(528, 248), UP)
    title(512, 240, 24, "Swatches")
    pixel(584, 280, "7e2553")
    pixel(376, 280, "1d2b53")
    send(motion(584, 280))
    pixel(563, 280, "fff1e8")
    # The lower console must never scroll text over the shared image.
    m.tool("console_send", id=5, text="/BIN/TST/FLOOD 100 1\n")
    m.step(35_000_000)
    pixel(572, 268, "7e2553")
    title(512, 240, 24, "Swatches")
    assert "100" in lines(5)

    # Minimise, restore from its taskbar button, and close the client.
    click(644, 248)
    pixel(584, 280, "1d2b53")
    click(300, 760)
    title(512, 240, 24, "Swatches")
    pixel(584, 280, "7e2553")
    click(695, 248)
    assert "exit 0" in lines(4)
    assert size(5) == (68, 20)

    # Resize via [#], maximise, restore and constrain movement to the desktop.
    send(motion(844, 200), DOWN, motion(764, 168), UP)
    assert size(5) == (58, 18), size(5)
    click(812, 200)
    assert size(5) == (126, 44), size(5)  # zoomed down to the taskbar
    click(988, 24)
    assert size(5) == (58, 18)
    send(motion(400, 200), DOWN, motion(2, 1), UP)
    send(motion(967, 666))  # the arrow off the titles
    title(0, 16, 60, "SHELL")
    send(F9)
    tiled("/BIN/SHELL")
    send(F10, text="desktop\n")
    title(0, 16, 60, "SHELL")
    send(F11, text="\n")
    title(144, 96, 70, "SHELL")
    send(F11)
    click(468, 24)
    assert size(5) is None and size(4) == (68, 20)

    # An icon launches the guest program directly without another terminal.
    send(motion(56, 225), DOWN, UP, clocks=45_000_000)
    title(256, 144, 60, "Pixel   Sprite Studio")
    pixel(272, 180, "ffec27")
    click(732, 152)
    assert size(5) is None
    # Workstation has no bitmap icons. Inverse video must still identify
    # the front window, and the fallback launcher initials must be legible.
    send(F10, text="theme WORK\n")
    assert screen_line(m.tool, 7, 4, 1) == "S"
    pixel(145, 97, "000000")
    pixel(144, 210, "000000")
    pixel(40, 58, "000000")
    assert not any("error" in s or "TRAP" in s for s in lines(1)), lines(1)


# The compatibility names must ship the same bytes as the default image.
for alias in ("build/system.img", "build/gui.img"):
    assert filecmp.cmp("build/default.img", alias, shallow=False), alias

# The explicit shell image still supports starting the desktop by hand.
with Machine("build/aevum-mcp", "build/kernel.c32n", "build/shell.img",
             "--graphics", "v2", "--disk-volatile") as machine:
    machine.await_prompt("/>")
    machine.line("gui")
    for _ in range(3):
        machine.step(50_000_000)
    assert "GUI theme FRIENDLY" in machine.console(), machine.console()
    desktop(machine)
print("V2 shell image launched the FRIENDLY object desktop from the shell")

# run's windows, consoles and titles are the text panes' (TERM=OFF, ruling R14: make/gui.mk).
with Machine("build/aevum-mcp", "build/kernel.c32n", os.environ.get("GUI_DESKTOP_IMAGE", "build/default.img"),
             "--graphics", "v2", "--disk-volatile") as machine:
    run(machine)
print("V2 desktop: overlap, input, repaint, resize, restore, switch, close and launch passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
