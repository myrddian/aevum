# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Exercise object identity, inspector actions and the guest Lisp runtime across boots."""

from pathlib import Path
import subprocess
import tempfile

from lisp_demos import Machine


DESK = "/HOME/USER/DESKTOP/"
IMAGE = "build/desktop-v2.img"


def disk(image, *args):
    subprocess.run(["build/cons32-disk", image, *args], check=True)


def write(image, path, data):
    source = image.with_suffix(".txt")
    source.write_text(data)
    disk(image, "write", source, path)


def boot(image, *options):
    return Machine("build/cons32-mcp", "build/kernel.c32n", image, "--graphics", "emulator_2", *options)


class Desktop:
    def __init__(self, machine):
        self.m = machine
        # The boot shells are TERM windows (TERM=ON), which this obsolete emulator_2 profile draws in
        # software: the GUI is busy with their first frames for about 300M clocks.
        for _ in range(7):
            machine.step(50_000_000)

    def send(self, *events, text="", clocks=16_000_000):
        words = list(events) + [0x07000000 | ord(c) for c in text]
        self.m.tool("console_send", id=1, events=words)
        self.m.step(clocks)

    def click(self, x, y, button=1):
        self.send(0x02000000 | (y << 10) | x, 0x03010000 | button, 0x03000000 | button)

    def drag(self, start, end):
        self.send(0x02000000 | (start << 10) | 60, 0x03010001,
                  0x02000000 | (end << 10) | 60, 0x03000001)

    def expect(self, row, text):
        line = self.m.tool("glyph_read", x=0, y=row, w=128, h=1)["lines"][0]
        assert text in line, (text, line, self.lines(1))

    def lines(self, number):
        return [s for s in self.m.tool("console_cells", id=number)["lines"] if s]

    def until(self, number, text, tries=12):
        """Steps until console number shows a line with text in it: a Listener or other console
        window starts in a TERM, which loads its program and types the Listener's form to it."""
        for _ in range(tries):
            if any(c["id"] == number for c in self.m.tool("console_list")["consoles"]) and any(
                    text in line for line in self.lines(number)):
                return
            self.m.step(50_000_000)
        raise AssertionError((text, self.lines(number)))

    def inspect(self, index, kind):
        self.click(60, 68 + 80 * index, 3)
        self.expect(14, "OBJECT INSPECTOR")
        self.expect(17, kind)

    def dismiss(self):
        self.send(0x01010029, 0x01000029)


def logo_object():
    # Logo's way in on the desktop, now that the bar's right end is the System Settings corner.
    with boot(IMAGE, "--disk-volatile") as machine:
        d = Desktop(machine)
        d.expect(36, "LOGO")
        d.inspect(6, "program")
        d.expect(24, "/BIN/LOGO")
        d.dismiss()
        d.click(60, 548)
        for _ in range(4):
            machine.step(50_000_000)
        assert sum(t["name"] == "LOGO" for t in machine.tool("task_list")["tasks"]) == 1
        d.expect(9, "LOGO")


def double_click():
    # A double click opens an object once; a click after the double-click time opens it again.
    with boot(IMAGE, "--disk-volatile") as machine:
        d = Desktop(machine)
        press = [0x02000000 | (228 << 10) | 60, 0x03010001, 0x03000001]
        d.send(*press, *press)
        for _ in range(3):
            machine.step(50_000_000)

        def pixels():
            return sum(t["name"] == "PIXEL" for t in machine.tool("task_list")["tasks"])
        assert pixels() == 1, machine.tool("task_list")
        d.click(60, 228)
        for _ in range(3):
            machine.step(50_000_000)
        assert pixels() == 2, machine.tool("task_list")


def create(image):
    with boot(IMAGE, "--disk-out", image) as machine:
        d = Desktop(machine)
        d.inspect(2, "program")
        d.expect(19, DESK[:-1])
        d.expect(24, "/BIN/PIXEL")
        d.click(320, 440)
        d.expect(41, "PIXEL")
        d.inspect(7, "shadow")
        d.expect(18, "LINK1")
        d.expect(22, "pixel")
        d.click(464, 440)
        for _ in range(3):
            machine.step(50_000_000)
        d.until(5, '("LINK1" "shadow" "/HOME/USER/DESKTOP/LINK1.OBJ")')
        d.expect(9, "LISP LISTENER")
        d.send(text="(read-text-file (car (cdr (cdr *object*))))\n", clocks=40_000_000)
        assert "TARGET=pixel" in d.lines(5), d.lines(5)
        d.send(text='(write-text-file "/HOME/USER/DESKTOP/TEST FILE.TXT" "hello from Lisp")\n', clocks=40_000_000)
        d.send(0x01010043, text="desktop\n")
        d.click(48, 696)  # Logo fills the first page, so the document is first on the second
        d.inspect(0, "document")
        d.expect(18, "@TEST FILE.TXT")
        d.send(text="o")
        d.until(6, "hello from Lisp")


def rename(image):
    disk(image, "rename", DESK + "PIXEL.OBJ", DESK + "ART.OBJ")
    write(image, DESK + "ART.OBJ", "ID=pixel\nCLASS=program\nNAME=Brush\nICON=paint\nTARGET=/BIN/PIXEL\n")
    with boot(image, "--disk-volatile") as machine:
        d = Desktop(machine)
        # FAT moves a renamed entry to the next free slot, the first on the second page.
        d.click(48, 696)
        d.expect(6, "BRUSH")
        d.click(48, 696)
        d.send(0x01010043, text="desktop link1\n")
        d.expect(17, "shadow")
        d.expect(23, "pixel")
        d.expect(24, "/BIN/PIXEL")
        d.dismiss()
        d.click(60, 548)
        machine.step(40_000_000)
        d.expect(9, "PIXEL")
        assert machine.tool("frame_read", x=272, y=180, w=1, h=1)["rows"] == ["ffec27"]


def invalid(image):
    disk(image, "rm", DESK + "ART.OBJ")
    # A new file takes the old slot. A dangling reference must never use that slot.
    write(image, DESK + "BAD.OBJ", "ID=oops\nCLASS=program\nTARGET=/BIN/PIXEL\n")
    for name, target in [("A", "b"), ("B", "a"), ("C", "shell"), ("D", "shell")]:
        uid = name if name in "AB" else "alias"
        write(image, DESK + name + ".OBJ",
              f"ID={uid}\nCLASS=shadow\nNAME={name}\nICON=shell\nTARGET={target}\n")
    with boot(image, "--disk-volatile") as machine:
        d = Desktop(machine)
        d.click(60, 228)
        d.expect(23, "Malformed object")
        d.dismiss()
        d.click(60, 628)
        d.expect(23, "Missing target")
        d.dismiss()
        d.click(48, 696)
        # The second page starts with the document, then the four shadows.
        for i in range(4):
            d.inspect(i + 1, "shadow")
            d.expect(23, "Shadow cycle" if i < 2 else "Duplicate ID")
            d.dismiss()
        d.click(48, 696)
        d.expect(6, "SHELL")
        assert not any("TRAP" in s or "open 2 " in s for s in d.lines(1)), d.lines(1)


def users(image):
    write(image, "/SYS/BOOT.CFG", "SESSION=/BIN/GUI\nUSER=ADA\nTHEME=WORK\nDESKTOP=ON\n")
    with boot(image, "--disk-volatile") as machine:
        d = Desktop(machine)
        d.inspect(2, "program")
        d.expect(19, "/HOME/ADA/DESKTOP")
        d.expect(20, "PIXEL.OBJ")
        d.dismiss()
        d.click(60, 468)
        d.until(5, "Starting native Lisp")  # the Listener's TERM window has the focus
        d.send(text="(+ 20 22)\n")
        d.until(5, "42")
        d.click(60, 148)
        machine.step(40_000_000)
        assert "PIXEL" in d.lines(6), d.lines(6)
        d.click(60, 68)
        d.until(7, "CONS-32 shell")
    disk(image, "mkdir", "/HOME/ADA")
    disk(image, "mkdir", "/HOME/ADA/DESKTOP")
    with boot(image, "--disk-volatile") as machine:
        d = Desktop(machine)
        d.click(60, 68)
        assert not any("open 2 " in s for s in d.lines(1)), d.lines(1)


def folders(image):
    with boot(IMAGE, "--disk-out", image) as machine:
        d = Desktop(machine)
        d.click(60, 712)
        d.expect(45, "desktop mkdir")
        d.send(text="Projects\n")
        d.expect(41, "PROJECTS")
        d.send(0x02000000 | (228 << 10) | 60, 0x03010001, 0x02000000 | (628 << 10) | 60)
        d.expect(45, "Release to move into   Projects")
        d.send(0x03000001)
        d.expect(1, "[Up] PROJECTS")
        d.inspect(0, "program")
        d.expect(19, DESK + "Projects")
        d.click(620, 440)
        d.inspect(2, "shadow")
        d.expect(21, DESK + "Projects")
        d.dismiss()
        d.click(60, 628)
        d.send(0x01010043, text="desktop mkdir Art Files\n")
        d.expect(11, "ART FILES")
        d.drag(68, 148)
        d.expect(1, "[Up] ART FILE")
        d.click(24, 24)
        d.expect(1, "[Up] PROJECTS")
        d.click(24, 24)
        d.inspect(2, "shadow")
        d.expect(21, DESK + "Projects/Art Files")
        d.dismiss()

    with boot(image, "--disk-volatile") as machine:
        d = Desktop(machine)
        d.click(60, 228)
        machine.step(40_000_000)
        d.expect(9, "PIXEL")
        d.click(732, 152)
        d.send(0x01010043, text="desktop pixel\n")
        d.expect(19, DESK + "Projects/Art Files")
        d.dismiss()
        d.drag(68, 24)
        d.expect(1, "[Up] PROJECTS")
        d.send(0x01010043, text="desktop link1\n")
        d.expect(21, DESK + "Projects")
        d.dismiss()
        d.click(60, 628)
        # Moving Pixel up reuses the first vacant slot in Projects.
        d.expect(6, "PIXEL")
        d.expect(11, "ART FILES")
        d.click(60, 148)
        d.expect(1, "[Up] ART FILE")
        d.expect(44, "[New folder]")

        # Lisp changes a descriptor while the GUI still holds its old revision.
        d.send(0x01010043, text="desktop\n")
        d.click(60, 468)
        d.until(5, "Starting native Lisp")
        d.send(text='(write-text-file "/HOME/USER/DESKTOP/MUSIC.OBJ" "changed")\n', clocks=40_000_000)
        d.until(5, "0")
        d.drag(308, 628)
        d.expect(45, "Desktop changed")
        d.send(0x01010043, text="desktop\n")
        d.click(60, 308)
        d.expect(23, "Malformed object")
        d.expect(19, DESK[:-1])

    # Refuse a colliding filename without changing either entry. The other
    # descriptor has its own ID, so this tests FileRename, not ID validation.
    write(image, DESK + "Projects/pixel.obj",
          "ID=other\nCLASS=console\nNAME=Other\nICON=shell\nTARGET=/BIN/SHELL\n")
    with boot(image, "--disk-volatile") as machine:
        d = Desktop(machine)
        d.send(0x01010043, text="desktop pixel\n")
        d.dismiss()
        d.drag(68, 24)
        d.expect(45, "Cannot move PIXEL.OBJ")
        d.send(0x01010043, text="desktop other\n")
        d.expect(16, "Other")
        d.expect(19, DESK + "Projects")
        d.dismiss()
        d.send(0x01010043, text="desktop pixel\n")
        d.expect(19, DESK + "Projects/Art Files")


    # IDs are unique across the whole tree, even on different pages.
    write(image, DESK + "Projects/COPY.OBJ",
          "ID=PiXeL\nCLASS=console\nNAME=Copy\nICON=shell\nTARGET=/BIN/SHELL\n")
    with boot(image, "--disk-volatile") as machine:
        d = Desktop(machine)
        d.click(60, 228)
        d.expect(23, "Duplicate ID")
        d.dismiss()
        d.send(0x01010043, text="desktop pixel\n")
        d.expect(45, "Duplicate ID pixel")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        saved = Path(directory) / "session.img"
        logo_object()
        double_click()
        create(saved)
        rename(saved)
        invalid(saved)
        users(saved)
        folders(Path(directory) / "projects.img")
    print("V2 objects: persistence, shadows, inspector, native Lisp, documents, user folders and cross-folder moves passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
