# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""The file explorer's Trash (/BIN/FILES, system/files): moving things to it, putting them back, deleting
for good and emptying it; and dragging a file or folder onto a folder, in the tree and in the list."""

import sys

from files_change import COPY, PASTE, at_work, chosen, menu_item, pick, refused
from files_disk import FILES, content, names, put, run, shell, sound
from files_window import (ARROW, BACKSPACE, DELETE, DOWN, ENTER, ESCAPE, F2, UP, Ask, Files, act, answer, choose, click, control,
                          erase, go, key, motion, open_files, settle, tap, typed)
from about import disk_tool, shell_run

TRASH = "/HOME/USER/TRASH"


def to_trash(m, name):
    pick(m, name)
    key(m, DELETE)
    settle(m, 1)
    assert Ask(m).title is None, vars(Ask(m))


def trashing(m):
    console = shell(m)
    f = at_work(m)
    to_trash(m, "A.TXT")
    f = Files(m)
    assert "A.TXT" not in f.names and f.status.startswith("B.TXT "), vars(f)  # the next one is chosen
    pick(m, "MIX")
    click(m, *f.button("trash"))
    settle(m, 1)
    go(m, "/WORK/TO")
    to_trash(m, "IN")
    # A second A.TXT keeps its own origin.
    shell_run(m, console, "cp /WORK/B.TXT /WORK/TO/A.TXT")
    settle(m, 1)
    choose(m, "A.TXT", "Move to Trash")
    f = Files(m)
    assert f.names == [], vars(f)
    click(m, *f.node("Trash"))
    settle(m, 2)
    f = Files(m)
    assert f.path == TRASH and f.names == ["IN", "MIX", "A 2.TXT", "A.TXT"], vars(f)
    assert "4 items" in f.status, f.status
    # In the Trash there is no Cut to it, no renaming, no new folder and no pasting.
    pick(m, "A.TXT")
    key(m, F2)
    settle(m, 1)
    assert Ask(m).title is None, vars(Ask(m))
    choose(m, "A 2.TXT", "Put Back")
    settle(m, 1)
    assert Files(m).names == ["IN", "MIX", "A.TXT"], vars(Files(m))
    choose(m, "MIX", "Put Back")
    settle(m, 1)
    # A name that is taken since asks for another.
    shell_run(m, console, "cp /WORK/B.TXT /WORK/A.TXT")
    choose(m, "A.TXT", "Put Back")
    ask = Ask(m)
    assert ask.title == "Put Back" and ask.lines[0] == "There is already a A.TXT there.", vars(ask)
    key(m, ESCAPE)
    settle(m, 1)
    assert Files(m).names == ["IN", "A.TXT"], vars(Files(m))
    choose(m, "A.TXT", "Put Back")
    erase(m, 5)
    typed(m, "Back.TXT")
    key(m, ENTER)
    settle(m, 1)
    # The folder it came from is gone.
    shell_run(m, console, "rm /WORK/TO/A.TXT")
    shell_run(m, console, "rm /WORK/TO")
    choose(m, "IN", "Put Back")
    refused(m, "The folder it came from is gone:", "/WORK/TO")
    assert Files(m).names == ["IN"], vars(Files(m))
    sound(m, console)


def trashing_after(disk):
    got = names(disk, "/WORK")
    assert {"A.TXT", "Back.TXT", "B.TXT", "MIX"} <= set(got) and "TO" not in got, got
    assert content(disk, "/WORK/Back.TXT") == FILES["A.TXT"] and content(disk, "/WORK/MIX/IN/C.TXT") == b"inner\n"
    assert names(disk, TRASH) == ["FROM.LST", "IN"] and names(disk, TRASH + "/IN") == ["D.TXT"], names(disk, TRASH)
    assert content(disk, TRASH + "/FROM.LST") == b"IN\t/WORK/TO/IN\n", content(disk, TRASH + "/FROM.LST")


def emptying(m):
    console = shell(m)
    at_work(m)
    for name in ("MIX", "B.TXT", "BIG.BIN"):
        to_trash(m, name)
    f = Files(m)
    free = f.status.split()[-3]
    click(m, *f.node("Trash"))
    settle(m, 2)
    # One item for good: Return is not a yes.
    choose(m, "B.TXT", "Delete for Good...")
    ask = Ask(m)
    assert ask.lines == ["Delete B.TXT for good?", "It cannot be put back."] and list(ask.at) == ["Delete", "Cancel"], vars(ask)
    key(m, ENTER)
    settle(m, 1)
    assert "B.TXT" in Files(m).names
    pick(m, "B.TXT")
    key(m, DELETE)
    settle(m, 1)
    answer(m, "Delete")
    settle(m, 1)
    f = Files(m)
    assert f.names == ["MIX", "BIG.BIN"], vars(f)
    menu_item(m, f.empty(), "Empty Trash...")
    ask = Ask(m)
    assert ask.lines == ["Delete the 2 items in the Trash for good?", "They cannot be put back."], vars(ask)
    answer(m, "Cancel")
    assert Files(m).names == ["MIX", "BIG.BIN"]
    menu_item(m, Files(m).node("Trash"), "Empty Trash...")
    answer(m, "Empty Trash")
    settle(m, 3)
    f = Files(m)
    assert f.names == [] and "0 items" in f.status and float(f.status.split()[-3]) > float(free), (free, vars(f))
    # With nothing in it there is nothing to ask.
    menu_item(m, f.empty(), "Empty Trash...")
    assert Ask(m).title is None, vars(Ask(m))
    key(m, ESCAPE)
    sound(m, console)


def emptying_after(disk):
    assert names(disk, TRASH) == [], names(disk, TRASH)
    assert not {"MIX", "B.TXT", "BIG.BIN"} & set(names(disk, "/WORK"))


def fast(m):
    """Keys that come faster than the program works each act on what the one before them did."""
    at_work(m)
    pick(m, "A.TXT")
    act(m, *tap(ARROW["down"]), *tap(DELETE))  # Down, Delete: B.TXT goes, not A.TXT
    settle(m, 1)
    f = Files(m)
    assert "A.TXT" in f.names and "B.TXT" not in f.names, vars(f)
    pick(m, "MIX")
    act(m, *tap(ENTER), *tap(DELETE))  # the folder that opened has nothing chosen
    settle(m, 1)
    f = Files(m)
    assert f.path == "/WORK/MIX" and f.names == ["IN", "A.TXT"] and (0, "Trash (1)") in f.tree, vars(f)
    click(m, *f.node("MIX"))
    settle(m, 1)
    act(m, *tap(ARROW["down"]), *tap(DELETE))  # in the tree: TO goes, not MIX
    settle(m, 1)
    f = Files(m)
    assert (2, "MIX") in f.tree and (2, "TO") not in f.tree, vars(f)
    f = go(m, "/WORK")
    pick(m, "A.TXT")
    act(m, *tap(F2), *tap(BACKSPACE), *tap(BACKSPACE), *tap(BACKSPACE), *tap(ENTER))  # the question has the rest
    settle(m, 1)
    chosen(m, "A.")


def fast_after(disk):
    assert content(disk, "/WORK/A.") == FILES["A.TXT"] and names(disk, TRASH) == ["B.TXT", "FROM.LST", "TO"]


def user_disk(disk):
    put(disk, "/SYS/BOOT.CFG", b"SESSION=/BIN/GUI\nUSER=ADA\nTHEME=WORK\nDESKTOP=ON\n")


def user(m):
    """Another user's Files keeps their own Trash, and their folders stay."""
    f = at_work(m)
    to_trash(m, "A.TXT")
    click(m, *Files(m).node("Trash"))
    settle(m, 1)
    assert Files(m).path == "/HOME/ADA/TRASH" and Files(m).names == ["A.TXT"], vars(Files(m))
    go(m, "/HOME")
    pick(m, "ADA")
    key(m, DELETE)
    settle(m, 1)
    f = Files(m)
    assert f.names == ["ADA"] and Ask(m).title is None, vars(f)


def drag(m, start, end, release=True, cancel=False):
    act(m, motion(*start), DOWN)
    act(m, motion(start[0] + 12, start[1] + 6))
    act(m, motion(*end))
    settle(m, 1)
    status = Files(m, dragging=True).status
    if cancel:
        key(m, ESCAPE)
    act(m, UP)
    settle(m, 1)
    return status


def dragging(m):
    console = shell(m)
    f = at_work(m)
    click(m, *f.twist("WORK"))
    settle(m, 1)
    f = Files(m)
    # Escape stops a drag, and so does letting go where nothing takes it.
    drag(m, f.spot("A.TXT"), f.spot("MIX"), cancel=True)
    drag(m, f.spot("A.TXT"), f.empty())
    drag(m, f.spot("A.TXT"), f.spot("B.TXT"))
    drag(m, f.spot("A.TXT"), f.node("SYS"))
    drag(m, f.spot("MIX"), f.spot("MIX"))
    f = Files(m)
    assert {"A.TXT", "B.TXT", "MIX"} <= set(f.names) and Ask(m).title is None, vars(f)
    drag(m, f.spot("B.TXT"), f.spot("TO"))  # onto a folder in the list
    f = Files(m)
    assert "B.TXT" not in f.names and f.path == "/WORK", vars(f)
    drag(m, f.spot("GAME.BAS"), f.node("MIX"))  # onto one in the tree
    f = Files(m)
    assert "GAME.BAS" not in f.names, vars(f)
    drag(m, f.spot("A.TXT"), f.spot("MIX"))  # a taken name asks, as pasting does
    assert Ask(m).title == "The name is taken", vars(Ask(m))
    answer(m, "Keep Both")
    settle(m, 1)
    f = Files(m)
    drag(m, f.spot("MIX"), f.spot("TO"))
    f = Files(m)
    assert "MIX" not in f.names, vars(f)
    drag(m, f.spot("DATA.BIN"), f.node("Trash"))
    f = Files(m)
    assert "DATA.BIN" not in f.names, vars(f)
    # A folder in the tree is dragged like one in the list.
    drag(m, f.node("TO"), f.node("LISP"))
    f = Files(m)
    assert "TO" not in f.names, vars(f)
    drag(m, f.node("SYS"), f.node("WORK"))
    settle(m, 1)
    f = Files(m)
    assert f.path == "/SYS" and (1, "SYS") in f.tree and (0, "Trash (1)") in f.tree, vars(f)
    sound(m, console)


def dragging_after(disk):
    assert names(disk, "/LISP/TO") == ["B.TXT", "IN", "MIX"], names(disk, "/LISP/TO")
    assert names(disk, "/LISP/TO/MIX") == ["A 2.TXT", "A.TXT", "GAME.BAS", "IN"], names(disk, "/LISP/TO/MIX")
    assert content(disk, "/LISP/TO/MIX/A 2.TXT") == FILES["A.TXT"]
    assert content(disk, TRASH + "/FROM.LST") == b"DATA.BIN\t/WORK/DATA.BIN\n"


def has(disk, path):
    parent, name = path.rsplit("/", 1)
    return name in names(disk, parent or "/")


def crafted_disk(disk):
    """A disk made elsewhere: a stored name with a slash, which no program here can write, and a Trash whose list says
    that an item came from a protected folder by way of another."""
    outside = b"../../../../WORK/B.TXT"
    stored = b"Crafted".ljust(len(outside), b"#")
    put(disk, "/WORK/MIX/" + stored.decode(), b"crafted\n")
    data = disk.read_bytes()
    assert data.count(stored) == 1, data.count(stored)
    disk.write_bytes(data.replace(stored, outside))
    for folder in ("/HOME", "/HOME/USER", TRASH, TRASH + "/IN"):
        if not has(disk, folder):
            disk_tool(disk, "mkdir", folder)
    put(disk, TRASH + "/C.TXT", b"c\n")
    put(disk, TRASH + "/FROM.LST", b"C.TXT\t/WORK/../SYS/C.TXT\nIN\tWORK/IN\n")


def crafted(m):
    at_work(m)
    go(m, "/WORK/MIX")
    f = Files(m)
    assert f.names == ["IN", "A.TXT"], vars(f)
    go(m, "/WORK")
    # Neither a copy nor a deletion follows the name out of the folder. A copy has what the list shows.
    pick(m, "MIX")
    control(m, COPY)
    go(m, "/WORK/TO")
    control(m, PASTE)
    settle(m, 2)
    assert Ask(m).title is None and Files(m).names == ["IN", "MIX"], vars(Files(m))
    go(m, "/WORK")
    to_trash(m, "MIX")
    go(m, TRASH)
    choose(m, "MIX", "Delete for Good...")
    answer(m, "Delete")
    settle(m, 2)
    refused(m, "Cannot delete all of MIX.", "It holds a damaged name. Run fsck.")
    choose(m, "C.TXT", "Put Back")
    refused(m, "Cannot put C.TXT back.")
    choose(m, "IN", "Put Back")
    refused(m, "Where IN came from is not known.", "Cut it and paste it where it belongs.")


def crafted_after(disk):
    assert content(disk, "/WORK/B.TXT") == FILES["B.TXT"]
    assert names(disk, "/WORK/TO/MIX") == ["A.TXT", "IN"], names(disk, "/WORK/TO/MIX")
    assert "B.TXT" not in names(disk, TRASH) and "C.TXT" in names(disk, TRASH) and "C.TXT" not in names(disk, "/SYS")


CHECKS = {"trashing": (None, trashing, trashing_after, None), "emptying": (None, emptying, emptying_after, None),
          "fast": (None, fast, fast_after, None),
          "user": (user_disk, user, None, None), "dragging": (None, dragging, dragging_after, None),
          "crafted": (crafted_disk, crafted, crafted_after, None)}

if __name__ == "__main__":
    for check in sys.argv[1:] or CHECKS:
        run(CHECKS, check)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
