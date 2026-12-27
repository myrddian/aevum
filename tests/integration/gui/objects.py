# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Exercise object identity, the object menu, Properties and the guest Lisp runtime across boots, on the
compact V2 desktop. props.py and object_menu.py test the window and the menu themselves."""

from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from compact import motion  # noqa: E402
from lisp_demos import Machine  # noqa: E402
from props_window import Screen, menu_at, props  # noqa: E402


DESK = "/HOME/USER/DESKTOP/"
IMAGE = "build/desktop-v2.img"
AWAY = 0x02000000 | (600 << 10) | 900  # the pointer off every text read


def disk(image, *args):
    subprocess.run(["build/aevum-disk", image, *args], check=True)


def write(image, path, data):
    source = image.with_suffix(".txt")
    source.write_text(data)
    disk(image, "write", source, path)


def boot(image, *options):
    return Machine("build/aevum-mcp", "build/kernel.c32n", image, "--graphics", "v2", *options)


class Desktop:
    def __init__(self, machine):
        self.m = machine
        for _ in range(4):
            machine.step(50_000_000)

    def send(self, *events, text="", clocks=16_000_000):
        """Events, whose motions are in screen pixels, and then text."""
        words = [motion(e & 1023, e >> 10 & 1023) if e >> 24 == 2 else e for e in events]
        words += [0x07000000 | ord(c) for c in text]
        # The machine's input queue has room for 32 events.
        for i in range(0, len(words), 24):
            for word in words[i:i + 24]:
                self.m.tool("input_push", word=word)
            self.m.step(2_000_000)
        self.m.step(clocks)

    def click(self, x, y, button=1):
        self.send(0x02000000 | (y << 10) | x, 0x03010000 | button, 0x03000000 | button)
        self.send(AWAY)

    def drag(self, start, end):
        self.send(0x02000000 | (start << 10) | 60, 0x03010001,
                  0x02000000 | (end << 10) | 60, 0x03000001)
        self.send(AWAY)

    def expect(self, row, text):
        """Whether cell row row of the screen has text, in any case."""
        line = Screen(self.m, 16 * row, 16 * row + 16).text(0, 16 * row, 128)
        assert text.lower() in line.lower(), (text, line, self.lines(1))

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

    def menu(self, index, item, count=4):
        """Chooses item from the menu of the page's object index, which has count items."""
        x, y = 60, 68 + 80 * index
        self.click(x, y, 3)
        menu = menu_at(self.m, x, y, count)
        assert item in menu.at, menu.items()
        self.click(*menu.at[item])

    def shown(self, name=None, error=None, **facts):
        """Checks the Properties window that shows, and closes it. A fact's _ stands for a blank."""
        for _ in range(12):
            window = props(self.m)
            if window:
                break
            self.m.step(16_000_000)
        else:
            raise AssertionError((name, facts, self.lines(1)[-4:]))
        assert name in (None, window.name), (name, vars(window))
        assert error is None or window.tray == "This object is broken: " + error, (error, vars(window))
        for fact, value in facts.items():
            value = value if len(value) <= 42 else "..." + value[-39:]  # as the window shortens it
            assert window.facts.get(fact.replace("_", " ")) == value, (fact, value, window.facts)
        self.dismiss()

    def properties(self, index, *args, count=4, **facts):
        self.menu(index, "Properties...", count)
        self.shown(*args, **facts)

    def dismiss(self):
        self.send(0x01010029, 0x07000000 | 27, 0x01000029)


def logo_object():
    # Logo's way in on the desktop, now that the bar's right end is the System Settings corner.
    with boot(IMAGE, "--disk-volatile") as machine:
        d = Desktop(machine)
        d.expect(36, "LOGO")
        d.properties(6, Kind="Program", Opens="/BIN/LOGO")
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
        d.properties(2, Kind="Program", File=DESK + "PIXEL.OBJ", Opens="/BIN/PIXEL")
        d.menu(2, "Make Shadow")
        d.expect(41, "PIXEL")
        d.properties(7, Kind="Shadow", ID="LINK1", Points_to="Pixel")
        d.menu(7, "Lisp Listener")
        for _ in range(3):
            machine.step(50_000_000)
        d.until(5, '("LINK1" "shadow" "/HOME/USER/DESKTOP/LINK1.OBJ")')
        d.expect(9, "LISP LISTENER")
        d.send(text="(read-text-file (car (cdr (cdr *object*))))\n", clocks=40_000_000)
        assert "TARGET=pixel" in d.lines(5), d.lines(5)
        d.send(text='(write-text-file "/HOME/USER/DESKTOP/TEST FILE.TXT" "hello from Lisp")\n', clocks=40_000_000)
        d.send(0x01010043, text="desktop\n")
        d.click(48, 696)  # Logo fills the first page, so the document is first on the second
        d.properties(0, Kind="Document", ID="@TEST FILE.TXT")
        d.menu(0, "Open")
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
        d.shown(Kind="Shadow", Points_to="Brush", Opens="/BIN/PIXEL")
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
        d.shown(error="Malformed object")
        d.click(60, 628)
        d.shown(error="Missing target")
        d.click(48, 696)
        # The second page starts with the document, then the four shadows.
        for i in range(4):
            d.properties(i + 1, "ABCD"[i], "Shadow cycle" if i < 2 else "Duplicate ID", Kind="Shadow")
        d.click(48, 696)
        d.expect(6, "SHELL")
        assert not any("TRAP" in s or "open 2 " in s for s in d.lines(1)), d.lines(1)


def users(image):
    write(image, "/SYS/BOOT.CFG", "SESSION=/BIN/GUI\nUSER=ADA\nTHEME=WORK\nDESKTOP=ON\n")
    with boot(image, "--disk-volatile") as machine:
        d = Desktop(machine)
        d.properties(2, Kind="Program", File="/HOME/ADA/DESKTOP/PIXEL.OBJ")
        d.click(60, 468)
        d.until(5, "Starting native Lisp")  # the Listener's TERM window has the focus
        d.send(text="(+ 20 22)\n")
        d.until(5, "42")
        d.click(60, 148)
        machine.step(40_000_000)
        assert "FILES" in [t["name"] for t in machine.tool("task_list")["tasks"]], d.lines(1)
        d.click(60, 68)
        d.until(6, "AEVUM shell")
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
        d.expect(23, "desktop mkdir")
        d.send(text="Projects\n")
        d.expect(41, "PROJECTS")
        d.send(0x02000000 | (228 << 10) | 60, 0x03010001, 0x02000000 | (628 << 10) | 60)
        d.expect(0, "Release to move into   Projects")
        d.send(0x03000001)
        d.expect(1, "[Up] PROJECTS")
        d.properties(0, count=5, Kind="Program", File=DESK + "Projects/PIXEL.OBJ")
        d.menu(0, "Pin to Desktop", 5)
        d.properties(2, Kind="Shadow", Points_to="Pixel", Opens="/BIN/PIXEL", File=DESK + "LINK1.OBJ")
        d.click(60, 628)
        d.send(0x01010043, text="desktop mkdir Art Files\n")
        d.expect(11, "ART FILES")
        d.drag(68, 148)
        d.expect(1, "[Up] ART FILE")
        d.click(24, 24)
        d.expect(1, "[Up] PROJECTS")
        d.click(24, 24)
        d.properties(2, Kind="Shadow", Points_to="Pixel", Opens="/BIN/PIXEL")

    with boot(image, "--disk-volatile") as machine:
        d = Desktop(machine)
        d.click(60, 228)
        machine.step(40_000_000)
        d.expect(9, "PIXEL")
        d.click(732, 152)
        d.send(0x01010043, text="desktop pixel\n")
        d.shown(File=DESK + "Projects/Art Files/PIXEL.OBJ")
        d.drag(68, 24)
        d.expect(1, "[Up] PROJECTS")
        d.send(0x01010043, text="desktop link1\n")
        d.shown(Points_to="Pixel", Opens="/BIN/PIXEL")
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
        d.expect(0, "Desktop changed")
        d.send(0x01010043, text="desktop\n")
        d.click(60, 308)
        d.shown(error="Malformed object", File=DESK + "MUSIC.OBJ")

    # Refuse a colliding filename without changing either entry. The other
    # descriptor has its own ID, so this tests FileRename, not ID validation.
    write(image, DESK + "Projects/pixel.obj",
          "ID=other\nCLASS=console\nNAME=Other\nICON=shell\nTARGET=/BIN/SHELL\n")
    with boot(image, "--disk-volatile") as machine:
        d = Desktop(machine)
        d.send(0x01010043, text="desktop pixel\n")
        d.shown("Pixel")
        d.drag(68, 24)
        d.expect(0, "Cannot move PIXEL.OBJ")
        d.send(0x01010043, text="desktop other\n")
        d.shown("Other", File=DESK + "Projects/pixel.obj")
        d.send(0x01010043, text="desktop pixel\n")
        d.shown(File=DESK + "Projects/Art Files/PIXEL.OBJ")

    # IDs are unique across the whole tree, even on different pages.
    write(image, DESK + "Projects/COPY.OBJ",
          "ID=PiXeL\nCLASS=console\nNAME=Copy\nICON=shell\nTARGET=/BIN/SHELL\n")
    with boot(image, "--disk-volatile") as machine:
        d = Desktop(machine)
        d.click(60, 228)
        d.shown(error="Duplicate ID")
        d.send(0x01010043, text="desktop pixel\n")
        d.expect(0, "Duplicate ID pixel")


def sessions(directory):
    """One disk through five boots."""
    saved = directory / "session.img"
    create(saved)
    rename(saved)
    invalid(saved)
    users(saved)


def opening(directory):
    logo_object()
    double_click()


GROUPS = {"opening": opening, "sessions": sessions, "folders": lambda d: folders(d / "projects.img")}

if __name__ == "__main__":
    for name in sys.argv[1:] or GROUPS:
        with tempfile.TemporaryDirectory() as directory:
            GROUPS[name](Path(directory))
        print("V2 objects passed:", name)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
