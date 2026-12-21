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
        for _ in range(3):
            machine.step(50_000_000)

    def wait_listener(self):
        # The native compiler cold-starts on a sparse image. Wait for
        # the actual prompt, with a bounded failure for a stuck guest.
        for _ in range(12):
            self.m.step(25_000_000)
            if self.lines(5)[-1:] == ["LISP>"]:
                return
        raise AssertionError(self.lines(5))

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

    def inspect(self, index, kind):
        self.click(60, 68 + 80 * index, 3)
        self.expect(14, "OBJECT INSPECTOR")
        self.expect(17, kind)

    def dismiss(self):
        self.send(0x01010029, 0x01000029)


def create(image):
    with boot(IMAGE, "--disk-out", image) as machine:
        d = Desktop(machine)
        d.inspect(2, "program")
        d.expect(19, DESK[:-1])
        d.expect(24, "/BIN/PIXEL")
        d.click(320, 440)
        d.expect(36, "PIXEL")
        d.inspect(6, "shadow")
        d.expect(18, "LINK1")
        d.expect(22, "pixel")
        d.click(464, 440)
        d.wait_listener()
        d.expect(9, "LISP LISTENER")
        assert '("LINK1" "shadow" "/HOME/USER/DESKTOP/LINK1.OBJ")' in d.lines(5), d.lines(5)
        d.send(text="(read-text-file (car (cdr (cdr *object*))))\n", clocks=40_000_000)
        assert "TARGET=pixel" in d.lines(5), d.lines(5)
        d.send(text='(write-text-file "/HOME/USER/DESKTOP/TEST FILE.TXT" "hello from Lisp")\n', clocks=40_000_000)
        d.send(0x01010043, text="desktop\n")
        d.inspect(7, "document")
        d.expect(18, "@TEST FILE.TXT")
        d.send(text="o")
        for _ in range(5):
            machine.step(50_000_000)
        assert "hello from Lisp" in d.lines(6), d.lines(6)


def rename(image):
    disk(image, "rename", DESK + "PIXEL.OBJ", DESK + "ART.OBJ")
    write(image, DESK + "ART.OBJ", "ID=pixel\nCLASS=program\nNAME=Brush\nICON=paint\nTARGET=/BIN/PIXEL\n")
    with boot(image, "--disk-volatile") as machine:
        d = Desktop(machine)
        # FAT moves a renamed entry to the next free slot.
        d.expect(41, "BRUSH")
        d.send(0x01010043, text="desktop link1\n")
        d.expect(17, "shadow")
        d.expect(23, "pixel")
        d.expect(24, "/BIN/PIXEL")
        d.dismiss()
        d.click(60, 468)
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
        d.click(60, 548)
        d.expect(23, "Missing target")
        d.dismiss()
        d.click(48, 696)
        for i in range(4):
            d.inspect(i, "shadow")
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
        d.wait_listener()
        d.send(text="(+ 20 22)\n")
        assert "42" in d.lines(5), d.lines(5)
        d.click(60, 148)
        machine.step(40_000_000)
        assert "PIXEL" in d.lines(6), d.lines(6)
        d.click(60, 68)
        assert any("CONS-32 shell" in s for s in d.lines(7)), d.lines(7)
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
        d.expect(36, "PROJECTS")
        d.send(0x02000000 | (228 << 10) | 60, 0x03010001, 0x02000000 | (548 << 10) | 60)
        d.expect(45, "Release to move into   Projects")
        d.send(0x03000001)
        d.expect(1, "[Up] PROJECTS")
        d.inspect(0, "program")
        d.expect(19, DESK + "Projects")
        d.click(620, 440)
        d.inspect(2, "shadow")
        d.expect(21, DESK + "Projects")
        d.dismiss()
        d.click(60, 548)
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
        d.click(60, 548)
        # Moving Pixel up reuses the first vacant slot in Projects.
        d.expect(6, "PIXEL")
        d.expect(11, "ART FILES")
        d.click(60, 148)
        d.expect(1, "[Up] ART FILE")
        d.expect(44, "[New folder]")

        # Lisp changes a descriptor while the GUI still holds its old revision.
        d.send(0x01010043, text="desktop\n")
        d.click(60, 468)
        d.wait_listener()
        d.send(text='(write-text-file "/HOME/USER/DESKTOP/MUSIC.OBJ" "changed")\n', clocks=40_000_000)
        assert "0" in d.lines(5), d.lines(5)
        d.drag(308, 548)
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
        create(saved)
        rename(saved)
        invalid(saved)
        users(saved)
        folders(Path(directory) / "projects.img")
    print("V2 objects: persistence, shadows, inspector, native Lisp, documents, user folders and cross-folder moves passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
