# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""The compact V2 desktop as a client of the object server (../objserv.py tests the server itself). It logs
each class list it takes: at start, after a rescan from the Run box or another program, and from the server
that follows one that ended. The bar shows the scan's first problem, but not over a newer message. Where
the server cannot start the bar says so and the desktop still works, and where BOOT.CFG names none nothing
is said. A false server's lists do no harm. gui.v1 refuses the requests of its own old registry. Each guest
runs on its own copy of the image, all at once."""

import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from compact_bench import DOWN, IMAGE, UP, guest, motion, send  # noqa: E402
from desk_shell import boot_shell  # noqa: E402
from menus import BUILD, F10, NOTE_END, char, gui_log, tap, text  # noqa: E402
from objserv import SHIPPED, Probe, all_passed, image, step  # noqa: E402

NOT_RUNNING = "Object server not running"
NOTE = "The object server is not needed to read this.\n"


def until(m, what, check, seconds=30):
    for _ in range(4 * seconds):
        if check():
            return
        step(m)
    raise AssertionError((what, m.console()))


def lists(m):
    return [line for line in gui_log(m) if line.startswith("GUI classes")]


def takes(m, count, generation):
    """Waits for the desktop to log a list, which must be the next one it takes."""
    line = "GUI classes %d generation %d" % (count, generation)
    before = lists(m)
    if before[-1:] != [line]:
        until(m, line, lambda: lists(m) != before)
        assert lists(m)[-1] == line, (line, gui_log(m))


def shows(m, note):
    return text(m, NOTE_END - len(note), 0, len(note)) == note


def note_shows(m, note):
    """Waits for the bar's message, which ends before the gear."""
    until(m, note, lambda: shows(m, note))


def command(m, *lines):
    for line in lines:
        send(m, *tap(F10), *[char(c) for c in line + "\n"])


def consoles(m):
    return {c["id"]: m.tool("console_cells", id=c["id"])["lines"] for c in m.tool("console_list")["consoles"]}


def first_list(m):
    """Before anything else, as the bar's message goes after five seconds."""
    takes(m, SHIPPED, 1)
    note_shows(m, "Bad class file BAD.CLS")


def refreshed(m, probe):
    """A new file counts once `desktop` or another program has had the folder read again."""
    free = probe("ranges")
    assert probe("add late LATE.CLS") == ["ADDED"]
    command(m, "desktop")
    takes(m, SHIPPED + 1, 2)
    note_shows(m, "Bad class file BAD.CLS")
    assert probe("add bad BAD.CLS") == ["ADDED"]
    assert probe("rescan") == ["RESCAN %d" % (SHIPPED + 2)]
    takes(m, SHIPPED + 2, 3)
    assert probe("ranges") == free


def refused(m, probe):
    all_passed(probe, "gui", 4)


def restarted(m, probe):
    """The desktop asks the next server, says nothing of the short outage and goes on working."""
    free = probe("ranges")
    assert probe("kill") == ["KILLED"]
    takes(m, SHIPPED + 2, 1)
    assert probe("ranges") == free
    before = set(consoles(m))
    command(m, "split")
    until(m, "a new shell", lambda: any("AEVUM shell" in line for number, lines in consoles(m).items()
                                        if number not in before for line in lines))
    assert not shows(m, NOT_RUNNING)


def quiet_start(m):
    takes(m, SHIPPED, 1)
    step(m)
    assert text(m, NOTE_END - 8, 0, 8).strip() == "", text(m, 60, 0, 63)


def suffix(m, probe):
    assert probe("add rival ZRIVAL.CLS .SPR,.RIV") == ["ADDED"]
    assert probe("rescan") == ["RESCAN %d" % (SHIPPED + 1)]
    takes(m, SHIPPED + 1, 2)
    note_shows(m, "Suffix taken: ZRIVAL.CLS")


def limit(m, probe):
    assert probe("fill 64") == ["FILLED"]
    assert probe("rescan") == ["RESCAN 64"]
    takes(m, 64, 3)
    note_shows(m, "Over 64 classes")


def missing(m, probe):
    assert probe("clear") == ["CLEARED"]
    assert probe("rescan") == ["RESCAN 0"]
    takes(m, 0, 4)
    note_shows(m, "No classes in /SYS/CLASSES")


def after_a_newer_message(m, probe):
    """What a person does while the folder is read keeps the bar. The problem follows it."""
    assert probe("block") == ["BLOCKED"]
    command(m, "desktop", "nosuch")
    takes(m, 0, 5)
    assert shows(m, "not found: nosuch"), text(m, 60, 0, 63)
    note_shows(m, "Cannot read /SYS/CLASSES")


def not_running(m):
    """The kernel cannot start the service. A text file on the desktop still opens."""
    note_shows(m, NOT_RUNNING)
    send(m, motion(60, 68), DOWN, UP)
    until(m, "Emacs with the file", lambda: any(NOTE.strip() in line for lines in consoles(m).values()
                                                for line in lines))
    assert any(t["name"] == "EMACS" for t in m.tool("task_list")["tasks"]), m.tool("task_list")
    until(m, "the message's end", lambda: not shows(m, NOT_RUNNING))
    for _ in range(32):
        step(m)
        assert not shows(m, NOT_RUNNING), "said twice"
    assert not lists(m), gui_log(m)


def not_wanted(m):
    for _ in range(48):
        step(m)
        assert not shows(m, NOT_RUNNING)
    assert not lists(m), gui_log(m)


def false_server(m, probe):
    """Only a list that was asked for is taken, only if it is whole and only once. Its strings are ended."""
    free = probe("ranges")
    all_passed(probe, "pose", 5)
    assert lists(m) == ["GUI classes 1 generation 7"], gui_log(m)
    note_shows(m, " " + "P" * 63)
    assert probe("ranges") == free


def service(disk, line):
    """Replaces the SERVICE= line of the image's BOOT.CFG."""
    old = "SERVICE=/BIN/OBJSERV\n"
    config = disk.with_suffix(".cfg")
    subprocess.run([BUILD / "aevum-disk", disk, "get", "/SYS/BOOT.CFG", config], check=True)
    assert old in config.read_text()
    config.write_text(config.read_text().replace(old, line))
    subprocess.run([BUILD / "aevum-disk", disk, "write", config, "/SYS/BOOT.CFG"], check=True)


def no_program(disk):
    """A service that is not there, and a file as the only object on the desktop."""
    service(disk, "SERVICE=/BIN/NOPE\n")
    note = disk.with_suffix(".txt")
    note.write_text(NOTE)
    for folder in ("/HOME/USER", "/HOME/USER/DESKTOP"):
        subprocess.run([BUILD / "aevum-disk", disk, "mkdir", folder], check=True)
    subprocess.run([BUILD / "aevum-disk", disk, "put", note, "/HOME/USER/DESKTOP/NOTE.TXT"], check=True)


# For each guest, the class files added to its image, the image's other changes, the checks from its boot
# on and those that need the probe.
GUESTS = {
    "broken": ({"BAD.CLS": "CLASS=bad\n"}, None, (first_list,), (refreshed, refused, restarted)),
    "shipped": ({}, None, (quiet_start,), (suffix, limit, missing, after_a_newer_message)),
    "stopped": ({}, no_program, (not_running,), ()),
    "alone": ({}, lambda disk: service(disk, ""), (not_wanted,), (false_server,)),
}


def run(tmp, name):
    fixtures, change, first, probed = GUESTS[name]
    folder = Path(tmp) / name
    folder.mkdir()
    disk = image(folder, IMAGE, "disk.img", fixtures)
    if change:
        change(disk)
    with guest(BUILD, disk) as m:
        until(m, "the desktop", lambda: m.tool("video_inspect")["width"] == 1024)
        for check in first:
            check(m)
            print("classes: %s passed" % check.__name__, flush=True)
        if probed:
            probe = Probe(m, boot_shell(m.tool, lambda: step(m)))
        for check in probed:
            check(m, probe)
            print("classes: %s passed" % check.__name__, flush=True)


def main():
    names = sys.argv[1:] or list(GUESTS)
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(len(names)) as pool:
        for done in [pool.submit(run, tmp, name) for name in names]:
            done.result()


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
