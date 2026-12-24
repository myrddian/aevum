# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""The compact V2 desktop as a client of the object server (../objserv.py tests the server itself). It logs
each class list it takes: at start, after a rescan from the Run box or another program, and from the server
that follows one that ended. The bar shows the scan's first problem, but not over a newer message. Where
the server cannot start the bar says so and the desktop still works, and where BOOT.CFG names none nothing
is said. Nor does it say that before five seconds have passed, or twice in one outage, and a server that
runs but gives no list is not called missing. One that ends with a request of the desktop's and another
program's open costs neither its next list. What is posted to a full port or no server is posted again.
A false server's lists do no harm. gui.v1 refuses the requests of its own old registry. Each guest
runs on its own copy of the image, all at once."""

import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from compact_bench import DOWN, IMAGE, UP, guest, motion, send  # noqa: E402
from desk_shell import boot_shell  # noqa: E402
from machine_slots import slot  # noqa: E402
from menus import BUILD, F10, NOTE_END, char, gui_log, tap, text  # noqa: E402
from objserv import SHIPPED, Probe, all_passed, image, step  # noqa: E402

HANDLES = 19  # the checks of the probe's verb handles
NOT_RUNNING = "Object server not running"
NOT_ANSWERING = "Object server not answering"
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


def shells_shown(m):
    """MAIN's shell opens its window beside the boot shell's, and holds one more range while it does."""
    until(m, "both shells' windows", lambda: {"GUI lists 0", "GUI lists 1"} <= set(gui_log(m)))
    step(m)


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


def ended_while_asked(m, probe):
    """The server ends as a program waits for a rescan, just after `desktop` has asked for one too and while
    the desktop's own request is open. That is so for sure once other watchers hold all the places. The
    program gets the next server's answer, or is told there is none. The desktop takes lists again and
    nobody keeps a range."""
    free = int(probe("ranges")[0].split()[1])
    path = probe.start("hold", True)
    until(m, "the desktop's open request", lambda: probe("ranges") == ["RANGES %d" % (free - 5)])
    before = lists(m)
    command(m, "desktop")
    assert probe("kill rescan") == ["KILLED"]
    answers = [line[line.index("RESCAN"):] for lines in consoles(m).values() for line in lines
               if "RESCAN" in line and "kill" not in line]
    assert answers in (["RESCAN %d" % (SHIPPED + 2)], ["RESCAN -100"]), answers
    until(m, "the next server's list", lambda: lists(m) != before)  # its first, or the one after the rescan
    assert lists(m)[-1] in ["GUI classes %d generation %d" % (SHIPPED + 2, n) for n in (1, 2)], gui_log(m)
    assert probe.finish(path)[-1] == "PASS places_held"
    assert probe("add next NEXT.CLS") == ["ADDED"]
    assert probe("rescan") == ["RESCAN %d" % (SHIPPED + 3)]
    until(m, "a later list", lambda: lists(m)[-1].startswith("GUI classes %d " % (SHIPPED + 3)))
    assert probe("ranges") == ["RANGES %d" % free]


def places_held(m, probe):
    """A server that runs but has no place for the desktop is not called missing. It gives the list later."""
    path = probe.start("hold", True)
    for _ in range(40):
        step(m)
        assert not shows(m, NOT_RUNNING)
        if shows(m, NOT_ANSWERING):
            break
    else:
        raise AssertionError((text(m, 60, 0, 63), m.console()))
    before = lists(m)
    assert probe.finish(path)[-1] == "PASS places_held"
    until(m, "the next list", lambda: lists(m) == before + ["GUI classes %d generation 1" % SHIPPED])
    until(m, "the message's end", lambda: not shows(m, NOT_ANSWERING))


def outage(m, probe):
    """With its program gone the server stays away. The bar says so on the fifth of the desktop's checks,
    one a second, for five seconds and only once."""
    m.tool("console_send", id=probe.console, text="rm /BIN/OBJSERV\n")
    probe.start("kill")
    until(m, "the server's end", lambda: all(t["name"] != "OBJSERV" for t in m.tool("task_list")["tasks"]))
    shown = []
    for _ in range(80):
        shown.append(shows(m, NOT_RUNNING))
        assert not shows(m, NOT_ANSWERING)
        step(m)
    first = shown.index(True)
    length = shown.count(True)
    assert 15 <= first <= 22 and 16 <= length <= 26, (first, length)
    assert all(shown[first:first + length]), shown


def refreshed_unserved(m, probe):
    """A refresh with no server there is kept for the next one, which can have read the folder before it."""
    free = probe("ranges")
    for _ in range(5):
        command(m, "desktop")
        step(m)
        out = probe("late")
        if out != ["EARLY"]:
            break
    assert len(out) == 4 and all(line.startswith("PASS ") for line in out), out
    assert probe("ranges") == free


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


def held_ranges(m, probe):
    """No request takes a range that the desktop holds for something else, and the desktop goes on."""
    free = probe("ranges")
    all_passed(probe, "handles", HANDLES)
    assert probe("ranges") == free
    assert text(m, 1, 0, 7).strip(), "the bar is gone"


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
    "broken": ({"BAD.CLS": "CLASS=bad\n"}, None, (first_list,), (refreshed, refused, restarted, ended_while_asked)),
    "shipped": ({}, None, (quiet_start,), (suffix, limit, missing, after_a_newer_message)),
    "outage": ({}, None, (quiet_start,), (places_held, outage, refreshed_unserved)),
    "stopped": ({}, no_program, (not_running,), ()),
    "alone": ({}, lambda disk: service(disk, ""), (not_wanted,), (false_server, held_ranges)),
}


def run(tmp, name):
    fixtures, change, first, probed = GUESTS[name]
    folder = Path(tmp) / name
    folder.mkdir()
    disk = image(folder, IMAGE, "disk.img", fixtures)
    if change:
        change(disk)
    with slot(), guest(BUILD, disk) as m:
        until(m, "the desktop", lambda: m.tool("video_inspect")["width"] == 1024)
        for check in first:
            check(m)
            print("classes: %s passed" % check.__name__, flush=True)
        if probed:
            probe = Probe(m, boot_shell(m.tool, lambda: step(m)))
            shells_shown(m)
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
