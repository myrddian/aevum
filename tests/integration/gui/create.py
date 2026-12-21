# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Edit and run real C, HolyC32 and native Lisp games on the minimum V2 device."""

from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import sys

from lisp_demos import Machine


def point(x, y):
    return 0x02000000 | ((32 + y) << 10) | (512 + x)


def key(scan):
    return [0x01010000 | scan, 0x01000000 | scan]


def fixtures(folder, disk):
    sprite = struct.pack("<4sIII8B", b"SPR1", 8, 1, 7, 3, *([0] * 7)) + bytes([11]) * 64 + bytes(128)
    song = struct.pack("<4sIII", b"MUS1", 120, 1, 0) + bytes([0, 1, 2, 3, 12, 0, 0, 0])
    song += bytes([69, 1, 1, 1]) * 4 + bytes(240)
    for path, data in [("S.SPR", sprite), ("T.TIL", bytes([0xcc]) * 32), ("M.MUS", song)]:
        (folder / path).write_bytes(data)
        subprocess.run(["build/cons32-disk", disk, "put", folder / path, "/WORK/" + path], check=True)


class Studio:
    def __init__(self, machine):
        self.m = machine
        for _ in range(3):
            self.m.step(50_000_000)

    def send(self, text="", events=(), clocks=14_000_000):
        self.m.tool("console_send", id=1, events=list(events) + [0x07000000 | ord(c) for c in text])
        self.m.step(clocks)

    def click(self, x, y):
        self.send(events=[point(x, y), 0x03010001, 0x03000001])

    def pixel(self, x, y):
        return self.m.tool("frame_read", layer="raster", x=512+x, y=32+y, w=1, h=1)["rows"][0]

    def shell(self):
        return [s for s in self.m.tool("console_cells", id=3)["lines"] if s][-5:]

    def check_tab(self, i):
        for _ in range(6):
            if self.pixel(12 + 80*i, 8) == "0a":
                return
            self.m.step(10_000_000)
        assert self.pixel(12 + 80*i, 8) == "0a", (i, self.shell())

    def path_chunk(self, text, size):
        self.send(text)
        # The input mailbox has eight slots. Wait for the path caret to
        # advance before sending the next chunk or the Import click.
        for _ in range(12):
            if self.pixel(16 + size * 8, 438) == "0a":
                return
            self.m.step(5_000_000)
        assert self.pixel(16 + size * 8, 438) == "0a", (text, self.shell())

    def assets(self):
        self.send(events=key(60))
        self.check_tab(2)
        self.click(168, 300)
        for path, x in [("S.SPR", 160), ("T.TIL", 60), ("M.MUS", 300)]:
            self.path_chunk("/WORK/", 6)
            self.path_chunk(path, 6 + len(path))
            self.click(x, 482)
        self.send(events=key(59))
        self.check_tab(1)
        self.send(events=[point(68, 128), 0x03010001, point(164, 128), 0x03000001])
        for _ in range(6):
            if self.pixel(60, 120) == self.pixel(108, 120) == "0c":
                break
            self.m.step(10_000_000)
        assert self.pixel(60, 120) == self.pixel(108, 120) == "0c"
        self.send("z")
        for _ in range(10):
            if self.pixel(60, 120) != "0c":
                break
            self.m.step(5_000_000)
        assert self.pixel(60, 120) != "0c"
        self.click(68, 128)

    def code(self, lang):
        self.send(events=key(58))
        self.check_tab(0)
        lisp = lang == "lisp"
        path = "system/create/start.lsp" if lisp else "system/create/start.c"
        lines = Path(path).read_text().splitlines()
        prefix = "(defparameter *x* " if lisp else "static int x = "
        row = next(i for i, s in enumerate(lines) if s.startswith(prefix))
        y = 64 + row * 16
        x = 48 + len(prefix) * 8
        pixels = self.m.tool("frame_read", layer="raster", x=560, y=y+32, w=64, h=16)["rows"]
        assert any(12 in bytes.fromhex(line) for line in pixels), (lang, pixels)
        self.click(x + 2, y + 6)
        self.send("2", key(76))

    def broken(self, lang):
        self.send("(" if lang == "lisp" else "@")
        self.send(events=key(62))
        for _ in range(10):
            self.m.step(50_000_000)
            if self.pixel(252, 8) == "0a":
                break
        self.check_tab(3)
        self.send(events=key(58))
        self.send(events=[0x010100e0, *key(29), 0x010000e0])

    def rgb(self, x, y):
        return self.m.tool("frame_read", x=x, y=y, w=1, h=1)["rows"][0].lower()

    def play(self, command="", win=False):
        self.send(command, [] if command else key(62))
        for _ in range(18):
            self.m.step(50_000_000)
            if self.m.tool("video_inspect")["width"] == 640 and self.rgb(80, 48) == "00e436":
                break
        self.m.step(25_000_000)
        assert self.rgb(80, 48) == "00e436", (self.rgb(80, 48), self.shell())
        assert self.rgb(80, 80) == "29adff"
        assert self.m.tool("sound_inspect")["voices"][0]["freq"] == 167392
        for event in key(79):
            self.m.tool("input_push", word=event)
        self.m.step(12_000_000)
        assert self.rgb(112, 48) == "00e436"
        assert self.rgb(80, 48) == "1d2b53"
        assert self.m.tool("sound_inspect")["voices"][4]["freq"]
        if win:
            banner = self.m.tool("frame_read", x=292, y=232, w=56, h=16)["rows"]
            assert any("ffec27" in row.lower() for row in banner), banner[6]
        self.m.tool("input_push", word=0x07000071)
        self.m.step(45_000_000)

    def await_shell(self):
        for _ in range(12):
            if self.shell()[-1:] == ["/>"]:
                return
            self.m.step(5_000_000)
        raise AssertionError(self.shell())

    def run(self, lang):
        self.send("create test " + lang + "\n", clocks=50_000_000)
        self.check_tab(1)
        self.assets()
        if lang != "hc":
            self.send(events=key(58))
            self.broken(lang)
        if lang == "hc":
            self.send("0", key(59))
            for x, y in [(17, 3), (2, 6), (15, 10), (1, 13)]:
                self.click(20 + x * 24, 80 + y * 24)
        self.code(lang)
        self.play(win=lang == "hc")
        self.check_tab(0)
        self.send(events=key(41))
        self.await_shell()
        self.send("create test\n", clocks=50_000_000)
        self.check_tab(1)
        assert self.pixel(60, 120) == "0c"
        self.send(events=key(41))
        if lang == "c":
            self.play("/WORK/TEST/PLAY\n")
        elif lang == "lisp":
            self.play("/SYS/LIB/LISPCART /WORK/TEST\n")
        self.await_shell()


def test(lang):
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        src, dst = folder / "in.img", folder / "out.img"
        shutil.copyfile("build/compat/gui-v2.img", src)
        fixtures(folder, src)
        with Machine("build/cons32-mcp", "build/kernel.c32n", src,
                     "--graphics", "emulator_2", "--disk-out", dst) as m:
            Studio(m).run(lang)
        source = "GAME." + ("LSP" if lang == "lisp" else lang.upper())
        subprocess.run(["build/cons32-disk", dst, "get", "/WORK/TEST/" + source, folder / source], check=True)
        assert ("*x* 2)" if lang == "lisp" else "x = 2,") in (folder / source).read_text()
        print("CREATE", lang, "passed")


def desktop_game():
    # Use the physical input queue. Pushing directly into console 1 would bypass
    # the switch to the game's console, and could conceal a lost foreground.
    with Machine("build/cons32-mcp", "build/kernel.c32n", "build/compat/default.img",
                 "--graphics", "emulator_2", "--disk-volatile") as m:
        def push(*events):
            for event in events:
                m.tool("input_push", word=event)

        def log():
            return m.tool("console_cells", id=1)["lines"]

        def tasks():
            return [t["name"] for t in m.tool("task_list")["tasks"]]

        studio = Studio(m)
        push(0x02000000 | (388 << 10) | 60, 0x03010001, 0x03000001)
        m.step(50_000_000)
        assert "CREATE" in tasks(), log()
        consoles = len(m.tool("console_list")["consoles"])
        for quit_keys in ([0x01010014, 0x07000071, 0x01000014], key(41)):
            push(*key(62))
            for _ in range(18):
                m.step(25_000_000)
                if m.tool("video_inspect")["width"] == 640:
                    break
            assert m.tool("video_inspect")["width"] == 640, log()
            assert "PLAY" in tasks(), log()
            loan = next(s for s in reversed(log()) if s.startswith("GUI lent "))
            push(*quit_keys)
            m.step(50_000_000)
            assert "PLAY" not in tasks() and "CREATE" in tasks(), log()
            assert loan.replace("lent", "returned") in log(), log()
            assert m.tool("video_inspect")["width"] == 1024
            for _ in range(6):
                if studio.rgb(50, 380) == "1d2b53":
                    break
                m.step(10_000_000)
            assert studio.rgb(50, 380) == "1d2b53"
            assert len(m.tool("console_list")["consoles"]) == consoles
        push(*key(41))
        m.step(50_000_000)
        assert "CREATE" not in tasks(), log()
        assert [s for s in log() if s][-1] == "GUI focus 1", log()
        print("CREATE desktop: Gem Run returned on Q and Escape, studio closed and shell regained focus")


if __name__ == "__main__":
    for language in sys.argv[1:] or ("c", "hc", "lisp"):
        if language == "desktop":
            desktop_game()
        else:
            test(language)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
