# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""The class registry on the compact V2 desktop, through the class probe (class_probe.c): the classes
of /SYS/CLASSES are listed and found from memory, a broken or doubled file costs only its own class,
the folder is read again on a rescan and on `desktop` in the Run box, at most 64 files are read, and
the desktop goes on without the folder. The bar's messages for a taken suffix, the limit and a missing
or unreadable folder run in a second guest, on a copy of the image without the broken files."""

import base64
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from compact_bench import CLOCK, IMAGE, guest, send  # noqa: E402
from desk_shell import boot_shell  # noqa: E402
from menus import BUILD, F10, NOTE_END, char, gui_log, tap, text  # noqa: E402

SHIPPED = 21


def valid(name, extra=""):
    return "CLASS=%s\nVERSION=1\nNAME=Fixture\nICON=file\nSERVER=program\nCODE=/BIN/EMACS\n%s" % (name, extra)


LONG = valid("long", "#")
FIXTURES = {
    "BAD.CLS": "CLASS=bad\n",
    "DUP1.CLS": valid("twin"),
    "DUP2.CLS": valid("twin"),
    "lower.cls": valid("lower"),
    "README.TXT": "Not a class file.\n",
    "LONG.CLS": LONG + "x" * (513 - len(LONG)),
    "NUL.CLS": valid("nul") + "\0",
    "ZRIVAL.CLS": valid("rival", "FILES=.SPR,.RIV\n"),
}
ERRORS = {
    "GUI class error BAD.CLS:-1",
    "GUI class error DUP1.CLS: duplicate",
    "GUI class error DUP2.CLS: duplicate",
    "GUI class error LONG.CLS:0",
    "GUI class error NUL.CLS:-1",
    "GUI class error ZRIVAL.CLS: duplicate",
}


def step(m, seconds=1):
    """settle, but the registry's own error lines on console 1 are expected."""
    for _ in range(seconds):
        m.step(CLOCK)
    assert not any("TRAP" in s or ("error" in s and not s.startswith("GUI class error")) for s in m.console()), \
        m.console()


class Probe:
    """Runs the probe from DESKTOP's shell, its output redirected to a file of its own."""

    def __init__(self, m):
        self.m, self.runs = m, 0
        self.shell = boot_shell(m.tool, lambda: step(m))

    def __call__(self, args):
        self.runs += 1
        path = "/WORK/C%d.TXT" % self.runs
        self.m.tool("console_send", id=self.shell, text="/BIN/TST/CLASSES %s > %s\n" % (args, path))
        for _ in range(60):
            step(self.m)
            try:
                data = base64.b64decode(self.m.tool("fs.read", path=path)["contentBase64"]).decode()
            except RuntimeError:
                continue
            if data.endswith("END\n"):
                out = data.splitlines()[:-1]
                assert not any(line.startswith("FAIL") for line in out), (args, out)
                return out
        raise AssertionError((args, self.m.tool("console_cells", id=self.shell)["lines"], self.m.console()[-6:]))


def rows(probe):
    """The listed classes by name, each as (server, run, files)."""
    out = probe("list")
    found = {f[1]: (int(f[2]), int(f[3]), f[4] if len(f) > 4 else "") for f in (s.split() for s in out[:-1])}
    assert out[-1] == "COUNT %d" % len(found), out
    return found


def note_shows(m, note):
    """The bar's message, which ends before the gear."""
    shown = text(m, NOTE_END - len(note), 0, len(note))
    assert shown == note, (note, text(m, 60, 0, 63))


def command(m, line):
    send(m, *tap(F10), *[char(c) for c in line + "\n"])
    step(m, 2)


def errors(m):
    return [line for line in gui_log(m) if line.startswith("GUI class error")]


def listed(m, probe):
    found = rows(probe)
    assert len(found) == SHIPPED + 2 and not {"bad", "twin", "long", "nul"} & set(found), found
    assert found["sprite"][2] == ".SPR,.PX" and found["rival"][2] == ".RIV", found
    assert "lower" in found, found
    log = gui_log(m)
    assert set(errors(m)) == ERRORS, log
    assert not any("README" in line for line in log), log


def looked_up(m, probe):
    assert probe("find sprite") == ["FOUND sprite /BIN/PIXEL"]
    assert probe("find Sprite") == ["FIND -1"]
    out = probe("refuse")
    assert len(out) == 4 and all(line.startswith("PASS ") for line in out), out


def from_memory(m, probe):
    """A new file counts only once the folder is read again, on request or from the Run box."""
    assert probe("add late LATE.CLS") == ["ADDED"]
    assert probe("find late") == ["FIND -1"]
    assert probe("rescan") == ["RESCAN %d" % (SHIPPED + 3)]
    note_shows(m, "Bad class file BAD.CLS")
    assert probe("find late") == ["FOUND late /BIN/EMACS"]
    assert probe("add bad BAD.CLS") == ["ADDED"]
    assert probe("rescan") == ["RESCAN %d" % (SHIPPED + 4)]
    assert probe("find bad") == ["FOUND bad /BIN/EMACS"]
    assert probe("add again AGAIN.CLS") == ["ADDED"]
    assert probe("find again") == ["FIND -1"]
    command(m, "desktop")
    assert probe("find again") == ["FOUND again /BIN/EMACS"]


def suffix(m, probe):
    """A class whose suffix is taken is valid and loaded without it, and the bar says so."""
    assert probe("add rival ZRIVAL.CLS .SPR,.RIV") == ["ADDED"]
    assert probe("rescan") == ["RESCAN %d" % (SHIPPED + 1)]
    note_shows(m, "Suffix taken: ZRIVAL.CLS")
    assert rows(probe)["rival"][2] == ".RIV"
    assert errors(m) == ["GUI class error ZRIVAL.CLS: duplicate"], gui_log(m)


def limit(m, probe):
    """The 64 files read come before ZRIVAL.CLS in name order."""
    assert probe("fill 64") == ["FILLED"]
    assert probe("rescan") == ["RESCAN 64"]
    note_shows(m, "Over 64 classes")
    assert errors(m)[1:] == ["GUI class error: Over 64 classes"], gui_log(m)
    found = set(rows(probe))
    assert {"z%02d" % i for i in range(64 - SHIPPED)} <= found and "z%02d" % (64 - SHIPPED) not in found, found


def empty(m, probe):
    assert probe("clear") == ["CLEARED"]
    assert probe("rescan") == ["RESCAN 0"]
    note_shows(m, "No classes in /SYS/CLASSES")
    assert errors(m)[2:] == ["GUI class error: No classes in /SYS/CLASSES"], gui_log(m)
    assert probe("list") == ["COUNT 0"]
    before = {c["id"] for c in m.tool("console_list")["consoles"]}
    command(m, "split")
    for _ in range(30):
        step(m)
        new = {c["id"] for c in m.tool("console_list")["consoles"]} - before
        if new and any("AEVUM shell" in line for line in m.tool("console_cells", id=max(new))["lines"]):
            return
    raise AssertionError(("no shell", m.console()[-6:]))


def unreadable(m, probe):
    """A folder that cannot be listed, here because it is a file, is no empty one."""
    assert probe("block") == ["BLOCKED"]
    assert probe("rescan") == ["RESCAN 0"]
    note_shows(m, "Cannot read /SYS/CLASSES")
    assert errors(m)[3:] == ["GUI class error: /SYS/CLASSES -4"], gui_log(m)


def image(tmp, name, fixtures):
    """A copy of the desktop image with the probe and fixtures on it."""
    disk = Path(tmp) / name
    shutil.copyfile(IMAGE, disk)
    files = {BUILD / "class-probe": "/BIN/TST/CLASSES"}
    for file, data in fixtures.items():
        source = Path(tmp) / file
        source.write_bytes(data.encode())
        files[source] = "/SYS/CLASSES/" + file
    for source, target in files.items():
        subprocess.run([BUILD / "aevum-disk", disk, "put", source, target], check=True)
    return disk


def main():
    with tempfile.TemporaryDirectory() as tmp:
        for fixtures, checks in ((FIXTURES, (listed, looked_up, from_memory)), ({}, (suffix, limit, empty, unreadable))):
            with guest(BUILD, image(tmp, "classes%d.img" % len(fixtures), fixtures)) as m:
                step(m, 8)  # the kernel is up, and TERM has been asked for
                probe = Probe(m)
                for check in checks:
                    check(m, probe)
                    print("classes: %s passed" % check.__name__, flush=True)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
