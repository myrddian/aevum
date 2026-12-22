# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Exercise the real Logo interpreter, input, audio, raster and project disk."""

from contextlib import contextmanager
import fcntl
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

from lisp_demos import Machine

# The suites that use the mouse or read glyph cells need one of the first two, which are obsolete.
# The third is the V2 hardware. It shows the V2 images.
DISPLAYS = {"v1": "emulator_1", "v2": "emulator_2", "hardware": "v2"}


def key(scan):
    return [0x01010000 | scan, 0x01000000 | scan]


class Logo:
    def __init__(self, machine, mode, fresh=True):
        self.m = machine
        self.window = mode in ("gui", "desktop")
        self.x, self.y = (512, 32) if self.window else (80, 16)
        if mode == "desktop":
            self.x, self.y = 256, 160
        for _ in range(3 if self.window else 2):
            machine.step(50_000_000)
        if mode == "desktop":
            self.shells(3)
        if mode != "logo":
            self.send("LOGO\n", clocks=50_000_000)
        if fresh:
            # Logo starts from the shell, which on DESKTOP gets the typed line through TERM.
            self.expect(240, 192, 11, tries=60)
            self.expect(240, 162, 7)

    def shells(self, count):
        """Waits for count consoles at SHELL's prompt: the rescue console and the boot shells. On
        DESKTOP the boot shell is a TERM window, which takes the typing once TERM has started it."""
        def prompts():
            found = 0
            for console in self.m.tool("console_list")["consoles"]:
                lines = [s for s in self.m.tool("console_cells", id=console["id"])["lines"] if s]
                found += lines[-1:] == ["/>"]
            return found
        for _ in range(20):
            if prompts() >= count:
                return
            self.m.step(25_000_000)
        raise AssertionError(("boot shells", prompts(), self.m.console()[-3:]))

    def send(self, text="", events=(), clocks=8_000_000):
        data = list(events) + [0x07000000 | ord(c) for c in text]
        # LIBGUI's input mailbox holds eight events.
        count = 6 if self.window else 64
        for i in range(0, len(data), count):
            self.m.tool("console_send", id=1, events=data[i:i + count])
            self.m.step(clocks if i + count >= len(data) else 6_000_000)
            if self.window and i + count < len(data):
                # Wait until the editor has drained this chunk before
                # putting another six characters in the eight-slot mailbox.
                for _ in range(60):
                    tasks = self.m.tool("task_list")["tasks"]
                    if any(t["name"] == "LOGO" and t["state"] == "sleeping" for t in tasks):
                        break
                    self.m.step(500_000)

    def click(self, x, y):
        motion = 0x02000000 | ((self.y + y) << 10) | (self.x + x)
        self.send(events=[motion, 0x03010001, 0x03000001])

    def pixel(self, x, y):
        part = self.m.tool("frame_read", layer="raster", x=self.x+x, y=self.y+y, w=1, h=1)
        return int(part["rows"][0], 16)

    def expect(self, x, y, value, tries=12):
        for _ in range(tries):
            if self.pixel(x, y) == value:
                return
            self.m.step(5_000_000)
        raise AssertionError((x, y, value, self.pixel(x, y), self.m.console()[-3:]))

    def interrupt_walk(self):
        def control():
            return self.m.tool("frame_read", layer="raster", x=self.x+8, y=self.y+417,
                               w=64, h=26)["rows"]

        idle = control()
        self.send("FD 140\n", clocks=125_000)
        for _ in range(100):
            if self.pixel(240, 192) == 0:
                break
            self.m.step(125_000)
        assert control() != idle
        self.send(events=key(41), clocks=125_000)
        for elapsed in range(1, 81):
            if control() == idle:
                break
            self.m.step(125_000)
        assert control() == idle
        print("Visible Stop after", elapsed * 125_000, "guest clocks")
        # An interrupted stroke stays visible and never reaches the target.
        assert self.pixel(240, 192) == 0
        self.m.step(10_000_000)
        assert self.pixel(240, 52) == 7
        self.send(events=key(41))
        self.click(252, 430)
        self.expect(240, 192, 11)

    def draw(self):
        self.send("FD 100\n")
        self.expect(240, 92, 11)
        self.expect(240, 142, 0)
        self.click(252, 430)
        self.expect(240, 142, 7)
        self.send(events=key(65))
        self.send("REPEAT 4 [FD 60 RT 90]")
        self.send(events=key(63))
        self.expect(240, 132, 11)
        self.expect(270, 132, 7)
        self.send(events=key(63))
        self.expect(251, 132, 11)
        self.send(events=key(62))
        self.expect(270, 132, 0)
        self.expect(300, 160, 0)
        self.expect(270, 192, 0)
        self.expect(240, 192, 11)
        self.send("FOREVER []\n")
        self.send(events=key(41))
        self.send(events=key(41))
        self.send("CS FD 30\n")
        self.expect(240, 162, 11)
        self.expect(270, 132, 7)

    def author(self):
        self.send(events=key(59))
        self.send('TO LINE :X\nFD :X\nEND\nLINE 72\n')
        self.send(events=key(62))
        self.expect(240, 90, 11)
        self.send('SAVE "TRIP\n', clocks=20_000_000)
        self.send(events=key(58))
        self.send("\n")
        self.send(events=key(79))
        self.send("\n", clocks=22_000_000)
        self.expect(300, 160, 0)
        self.click(30, 12)
        self.expect(240, 90, 11)
        self.expect(300, 160, 7)
        self.send("NOTE 60 180\n", clocks=3_000_000)
        assert self.m.tool("sound_measure", clocks=1_600_000)["nonsilent_frames"] > 0
        self.send(events=key(41))
        self.send(events=key(41))
        self.expect(329, 14, 11)

    def reopen(self):
        self.send('LOAD "TRIP\n')
        self.expect(36, 120, 1)
        self.send(events=key(62))
        self.expect(240, 120, 11)
        self.expect(240, 148, 0)

    def quit(self):
        self.send(events=key(224)[:1] + key(20) + key(224)[1:])
        self.m.step(20_000_000)
        tasks = self.m.tool("task_list")["tasks"]
        assert all(task["name"] != "LOGO" for task in tasks), tasks
        assert any(task["name"] == "SHELL" for task in tasks), tasks

    def desktop(self):
        def shells():
            return [(c["id"], c["w"], c["h"]) for c in self.m.tool("console_list")["consoles"]]

        def command(text):
            self.send(text + "\n", key(67), clocks=50_000_000)

        def logo_tasks():
            return [t["id"] for t in self.m.tool("task_list")["tasks"] if t["name"] == "LOGO"]

        # From an idle desktop, give the logo command twice before gui_open can reply.
        assert shells()[-1] == (3, 128, 43), shells()
        twice = (key(67) + [0x07000000 | ord(c) for c in "logo\n"]) * 2
        # These are desktop commands on console 1. Splitting them into
        # LIBGUI mailbox chunks can send the remaining keys to the new
        # LOGO client once it has opened, defeating the launch race.
        self.m.tool("console_send", id=1, events=twice)
        self.m.step(50_000_000)
        self.expect(240, 162, 11)
        self.click(252, 430)
        self.expect(240, 192, 11)
        ids = logo_tasks()
        assert len(ids) == 1 and shells()[-1] == (3, 64, 43), (ids, shells())
        self.send("FD 40\n", clocks=25_000_000)
        self.expect(240, 152, 11)

        # MAIN can still take commands. Bring back the same drawing from a different frame.
        self.send(events=key(68))
        self.send("ls -1 /WORK/LOGO\n")
        lines = self.m.tool("console_cells", id=3)["lines"]
        assert "TRIP.LGO" in lines, lines
        command("frame other")
        command("logo")
        assert logo_tasks() == ids
        self.expect(240, 152, 11)
        self.send("BK 40\n", clocks=25_000_000)
        self.expect(240, 192, 11)
        self.quit()
        assert shells()[2] == (3, 128, 43), shells()

        # The F10 launch in a half-width pane must leave room for the bottom controls.
        command("split")
        before = shells()
        command("logo")
        self.y = 272
        self.expect(240, 192, 11)
        self.expect(12, 420, 11)
        assert len(shells()) == len(before) and shells()[-1][2] == 14, shells()
        self.click(252, 430)
        self.quit()
        assert shells() == before, shells()


@contextmanager
def slot():
    """One of the places that all running Logo suites share, as many as there are cores. A place is
    a locked file, which the system unlocks when its process ends, however it ends."""
    folder = Path("build/logo-slots")
    folder.mkdir(exist_ok=True)
    files = [open(folder / str(i), "w") for i in range(os.cpu_count())]
    try:
        while True:
            for file in files:
                try:
                    fcntl.flock(file, fcntl.LOCK_EX | fcntl.LOCK_NB)
                except BlockingIOError:
                    continue
                yield
                return
            time.sleep(0.1)
    finally:
        for file in files:
            file.close()


@contextmanager
def boot(disk, gfx, *args):
    gfx = DISPLAYS[gfx]
    with slot(), Machine("build/aevum-mcp", "build/kernel.c32n", str(disk), "--graphics", gfx,
                         *args) as machine:
        yield machine


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        for version in ("v1", "v2"):
            suffix = "-" + version + ".img"
            saved = Path(directory) / ("saved" + suffix)
            cfg = Path(directory) / "BOOT.CFG"
            cfg.write_text("SESSION=/BIN/LOGO\n")
            shutil.copyfile("build/system" + suffix, saved)
            subprocess.run(["build/aevum-disk", saved, "write", cfg, "/SYS/BOOT.CFG"], check=True)
            with boot(saved, version) as m:
                app = Logo(m, "logo")
                app.interrupt_walk()
                app.draw()
                app.author()
            source = Path(directory) / ("trip-" + version + ".lgo")
            subprocess.run(["build/aevum-disk", saved, "get", "/WORK/LOGO/TRIP.LGO", source], check=True)
            assert source.read_text() == "TO LINE :X\nFD :X\nEND\nLINE 72\n", source.read_text()
            cfg.write_text("SESSION=/BIN/GUI\nUSER=USER\nTHEME=FRIENDLY\n")
            subprocess.run(["build/aevum-disk", saved, "write", cfg, "/SYS/BOOT.CFG"], check=True)
            with boot(saved, version) as m:
                app = Logo(m, "gui", fresh=False)
                app.expect(240, 90, 11)
                app.click(382, 430)
                app.reopen()
                app.click(252, 430)
                app.interrupt_walk()
                app.draw()
                app.quit()
                app.desktop()
            shell = Path(directory) / ("shell" + suffix)
            shutil.copyfile("build/system" + suffix, shell)
            with boot(shell, version) as m:
                app = Logo(m, "system")
                app.send("FD 45\n")
                app.expect(240, 147, 11)
                app.quit()
            print("Logo", version, "boot, shell, GUI, stepping, Stop, book, audio and saved procedure passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
