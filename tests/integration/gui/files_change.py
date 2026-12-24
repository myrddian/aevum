# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""What the file explorer (/BIN/FILES, system/files) changes on the disk: new folders, renaming, copying and
moving, by menu, toolbar and key; every refusal; a full disk; another disk; and stopping a copy. After
each the disk is looked at from outside, and the guest's own check finds no fault on it."""

import sys

from files_disk import BIG, FILES, LONG, content, fill, names, put, run, shell, sound
from files_window import (BACKSPACE, COPY, CUT, DELETE, ENTER, ESCAPE, F2, PASTE, WIDTH, X, Y, Ask, Files, answer, choose,
                          click, control, erase, go, key, menu, open_files, running, settle, typed)
from compact_bench import CLOCK
from about import disk_tool, shell_run


def at_work(m, path="/WORK"):
    open_files(m)
    return go(m, path)


def pick(m, name):
    click(m, *Files(m).spot(name))


def chosen(m, name):
    f = Files(m)
    assert f.status.startswith(name + "  ") or f.status == name, (name, f.status, Ask(m).lines)
    return f


def refused(m, *lines):
    ask = Ask(m)
    assert ask.title == "Files" and ask.lines == list(lines), vars(ask)
    key(m, ENTER)
    settle(m, 1)


def folders(m):
    f = at_work(m)
    click(m, *f.button("new"))
    typed(m, "Stuff")
    answer(m, "Create")
    f = chosen(m, "Stuff")
    # A name that is taken, whatever its case, and those that no disk takes.
    menu_item(m, f.empty(), "New Folder...")
    typed(m, "stuff")
    key(m, ENTER)
    settle(m, 1)
    refused(m, "Cannot make stuff.", "That name is taken.")
    click(m, *f.button("new"))
    typed(m, "a/b")
    key(m, ENTER)
    settle(m, 1)
    assert Ask(m).lines == ["A name has 1 to 40 plain characters", "and no slash:"], vars(Ask(m))
    erase(m, 3)
    key(m, ENTER)
    settle(m, 1)
    assert Ask(m).title == "New Folder", vars(Ask(m))
    typed(m, "Y" * 41)
    key(m, ENTER)
    settle(m, 1)
    assert Ask(m).title == "New Folder", vars(Ask(m))
    key(m, BACKSPACE)
    key(m, ENTER)
    settle(m, 1)
    chosen(m, "Y" * 40)
    click(m, *f.button("new"))
    typed(m, "Never")
    key(m, ESCAPE)
    settle(m, 1)
    assert Ask(m).title is None and "Never" not in Files(m).names


def folders_after(disk):
    assert names(disk, "/WORK") == sorted([n for n in FILES if "/" not in n] + ["MIX", "TO", "Stuff", "Y" * 40]), names(disk, "/WORK")


def menu_item(m, at, item):
    popup = menu(m, *at)
    assert item in popup.at, (item, popup.at)
    click(m, *popup.at[item])
    settle(m, 1)


def renaming(m):
    f = at_work(m)
    pick(m, "A.TXT")
    key(m, F2)
    erase(m, 5)
    typed(m, "First one.txt")
    key(m, ENTER)
    settle(m, 1)
    chosen(m, "First one.txt")
    choose(m, "First one.txt", "Rename...")
    erase(m, 13)
    typed(m, "FIRST ONE.TXT")  # only its case
    answer(m, "Rename")
    chosen(m, "FIRST ONE.TXT")
    key(m, F2)
    erase(m, 13)
    typed(m, "b.txt")
    key(m, ENTER)
    settle(m, 1)
    refused(m, "Cannot rename FIRST ONE.TXT.", "That name is taken.")
    # A folder chosen in the tree, which stays the one shown.
    click(m, *Files(m).node("WORK"))
    settle(m, 1)
    click(m, *Files(m).twist("WORK"))
    settle(m, 1)
    click(m, *Files(m).node("MIX"))
    settle(m, 1)
    key(m, F2)
    erase(m, 3)
    typed(m, "Mixed")
    key(m, ENTER)
    settle(m, 1)
    f = Files(m)
    assert f.path == "/WORK/Mixed" and (2, "Mixed") in f.tree and (2, "MIX") not in f.tree, vars(f)


def renaming_after(disk):
    got = names(disk, "/WORK")
    assert "FIRST ONE.TXT" in got and "Mixed" in got and "A.TXT" not in got and "B.TXT" in got, got
    assert content(disk, "/WORK/FIRST ONE.TXT") == FILES["A.TXT"] and names(disk, "/WORK/Mixed") == ["A.TXT", "IN"]


def copying(m):
    console = shell(m)
    f = at_work(m)
    pick(m, "A.TXT")
    control(m, COPY)
    control(m, PASTE)  # beside its original
    settle(m, 1)
    chosen(m, "A 2.TXT")
    pick(m, "A.TXT")
    click(m, *f.button("copy"))
    go(m, "/WORK/TO")
    click(m, *f.button("paste"))
    settle(m, 1)
    chosen(m, "A.TXT")
    # A taken name: Cancel, Keep Both, Replace.
    go(m, "/WORK/MIX")
    for how, shown in (("Cancel", None), ("Keep Both", "A 2.TXT"), ("Replace", "A.TXT")):
        control(m, PASTE)
        settle(m, 1)
        ask = Ask(m)
        assert ask.title == "The name is taken" and ask.lines == ["There is already a A.TXT here."], vars(ask)
        assert list(ask.at) == ["Replace", "Keep Both", "Cancel"], ask.at
        if how == "Replace":  # until then the one that was there is as it was
            assert shell_run(m, console, "cat /WORK/MIX/A.TXT") == ["other"]
        answer(m, how)
        if shown:
            chosen(m, shown)
    # A folder with all in it. One that is taken is never replaced.
    go(m, "/WORK")
    pick(m, "MIX")
    control(m, COPY)
    go(m, "/WORK/TO")
    control(m, PASTE)
    settle(m, 2)
    chosen(m, "MIX")
    control(m, PASTE)
    settle(m, 1)
    assert list(Ask(m).at) == ["Keep Both", "Cancel"], vars(Ask(m))
    answer(m, "Keep Both")
    settle(m, 1)
    chosen(m, "MIX 2")
    go(m, "/WORK/MIX/IN")
    control(m, PASTE)
    settle(m, 1)
    refused(m, "Cannot copy MIX.", "A folder cannot go into itself.")
    # A name at the limit still finds a free one of 40 characters.
    go(m, "/WORK")
    pick(m, LONG[:31])
    control(m, COPY)
    control(m, PASTE)
    settle(m, 1)
    sound(m, console)


def copying_after(disk):
    assert content(disk, "/WORK/A 2.TXT") == content(disk, "/WORK/TO/A.TXT") == content(disk, "/WORK/MIX/A.TXT") == b"first\n"
    assert names(disk, "/WORK/MIX") == names(disk, "/WORK/TO/MIX") == names(disk, "/WORK/TO/MIX 2") == ["A 2.TXT", "A.TXT", "IN"]
    assert content(disk, "/WORK/TO/MIX 2/IN/C.TXT") == b"inner\n"
    got = names(disk, "/WORK")
    assert LONG in got and LONG[:32] + " 2.TXT" in got and all("TMP" not in n for n in got), got


def moving(m):
    console = shell(m)
    f = at_work(m)
    pick(m, "BIG.BIN")
    control(m, CUT)
    go(m, "/WORK/TO")
    control(m, PASTE)
    settle(m, 2)
    chosen(m, "BIG.BIN")
    control(m, PASTE)  # a cut is used up
    settle(m, 1)
    assert Ask(m).title is None and Files(m).names.count("BIG.BIN") == 1
    go(m, "/WORK")
    pick(m, "A.TXT")
    click(m, *f.button("cut"))
    control(m, PASTE)
    settle(m, 1)
    refused(m, "A.TXT is already here.", "")
    go(m, "/WORK/MIX")
    control(m, PASTE)
    settle(m, 1)
    answer(m, "Replace")
    chosen(m, "A.TXT")
    go(m, "/WORK")
    pick(m, "MIX")
    control(m, CUT)
    go(m, "/WORK/MIX/IN")
    control(m, PASTE)
    settle(m, 1)
    refused(m, "Cannot move MIX.", "A folder cannot go into itself.")
    go(m, "/WORK/TO")
    control(m, PASTE)
    settle(m, 1)
    chosen(m, "MIX")
    # One that has gone since it was cut.
    go(m, "/WORK")
    pick(m, "B.TXT")
    control(m, CUT)
    shell_run(m, console, "rm /WORK/B.TXT")
    go(m, "/WORK/TO")
    control(m, PASTE)
    settle(m, 1)
    refused(m, "Cannot move B.TXT.", "It is no longer there.")
    sound(m, console)


def moving_after(disk):
    assert content(disk, "/WORK/TO/BIG.BIN") == BIG and content(disk, "/WORK/TO/MIX/A.TXT") == b"first\n"
    assert names(disk, "/WORK/TO") == ["BIG.BIN", "IN", "MIX"] and names(disk, "/WORK/TO/MIX") == ["A.TXT", "IN"]
    assert names(disk, "/WORK") == sorted([LONG, "DATA.BIN", "GAME.BAS", "TO"]), names(disk, "/WORK")


def protected(m):
    """Nothing in /BIN or /SYS changes, nor the folders that must stay, by key, toolbar or menu."""
    f = at_work(m)
    pick(m, "A.TXT")
    control(m, COPY)
    for path, name in (("/BIN", "ABOUT"), ("/SYS", "CLASSES"), ("/", "BIN"), ("/", "HOME"), ("/HOME", "USER"),
                       ("/HOME/USER", "DESKTOP")):
        f = go(m, path)
        pick(m, name)
        chosen(m, name)
        before = f.names
        for command in (F2, DELETE):
            key(m, command)
            settle(m, 1)
            assert Ask(m).title is None, (path, name, command, vars(Ask(m)))
        control(m, CUT)
        if path in ("/BIN", "/SYS"):
            control(m, PASTE)
            click(m, *f.button("new"))
        settle(m, 1)
        assert Ask(m).title is None and Files(m).names == before, (path, name, vars(Files(m)))
        choose(m, name, "Rename...")
        assert Ask(m).title is None, vars(Ask(m))
        key(m, ESCAPE)
    # What is copied from there is an ordinary file.
    go(m, "/SYS/CLASSES")
    pick(m, "BASIC.CLS")
    control(m, COPY)
    go(m, "/WORK")
    control(m, PASTE)
    settle(m, 1)
    chosen(m, "BASIC.CLS")


def full_disk(disk):
    put(disk, "/WORK/TO/BIG.BIN", b"small")
    fill(disk, 60_000)


def full(m):
    """A copy that does not fit leaves nothing, and the file it was to replace as it was."""
    console = shell(m)
    f = at_work(m)
    free = f.status.split()[-3:]
    pick(m, "BIG.BIN")
    control(m, COPY)
    control(m, PASTE)
    settle(m, 6)
    refused(m, "Cannot copy BIG.BIN.", "The disk is full.")
    f = Files(m)
    assert "BIG 2.BIN" not in f.names and f.status.split()[-3:] == free, (vars(f), free)
    go(m, "/WORK/TO")
    control(m, PASTE)
    settle(m, 1)
    answer(m, "Replace")
    settle(m, 6)
    refused(m, "Cannot copy BIG.BIN.", "The disk is full.")
    f = Files(m)
    assert f.names == ["IN", "BIG.BIN"] and f.rows[1][2] == "5", vars(f)
    # A move on the same disk needs no room.
    go(m, "/WORK")
    pick(m, "BIG.BIN")
    control(m, CUT)
    go(m, "/WORK/TO")
    control(m, PASTE)
    settle(m, 1)
    answer(m, "Replace")
    settle(m, 1)
    chosen(m, "BIG.BIN")
    sound(m, console)


def full_after(disk):
    assert content(disk, "/WORK/TO/BIG.BIN") == BIG and names(disk, "/WORK/TO") == ["BIG.BIN", "IN"]
    assert "BIG.BIN" not in names(disk, "/WORK")


def second_disk(folder):
    other = folder / "home.img"
    other.write_bytes(bytes(4 << 20))
    disk_tool(other, "format")
    return "--disk", f"3={other}"


def other_disk(m):
    console = shell(m)
    f = at_work(m, "/DISK3")
    # The kernel reads a disk's table at each turn from one to another: that must not keep the program busy.
    settle(m, 2)
    # Look often, at a rate no loop in the guest shares, or the count depends on how the two line up.
    busy = 0
    for _ in range(400):
        m.step(CLOCK // 199)
        busy += any(t["name"] == "FILES" and t["state"] == "running" for t in m.tool("task_list")["tasks"])
    assert busy < 200, busy
    assert f.path == "/DISK3" and f.names == [] and "31.8 MB" in f.status, vars(f)
    go(m, "/WORK")
    for name in ("MIX", "BIG.BIN"):
        pick(m, name)
        control(m, CUT)
        go(m, "/DISK3")
        control(m, PASTE)
        settle(m, 5)
        chosen(m, name)
        go(m, "/WORK")
        assert name not in Files(m).names, Files(m).names
    assert shell_run(m, console, "cat /DISK3/MIX/IN/C.TXT") == ["inner"]
    # A disk's own folder stays, and what is on another disk can only be deleted for good.
    go(m, "/")
    pick(m, "DISK3")
    for command in (F2, DELETE):
        key(m, command)
        settle(m, 1)
        assert Ask(m).title is None, vars(Ask(m))
    go(m, "/DISK3")
    pick(m, "BIG.BIN")
    key(m, DELETE)
    settle(m, 1)
    ask = Ask(m)
    assert ask.title == "Delete for good" and "another disk" in ask.lines[0], vars(ask)
    key(m, ENTER)  # Return is not a yes
    settle(m, 1)
    assert Ask(m).title is None and "BIG.BIN" in Files(m).names
    key(m, DELETE)
    settle(m, 1)
    answer(m, "Delete")
    settle(m, 2)
    assert Files(m).names == ["MIX"], vars(Files(m))
    sound(m, console)


def stop_disk(disk):
    put(disk, "/WORK/HUGE.BIN", BIG * 15)
    disk_tool(disk, "mkdir", "/WORK/LOTS")
    for i in range(40):
        put(disk, f"/WORK/LOTS/F{i}.BIN", BIG[:60_000])


def stopping(m):
    """Cancel, Escape and the close box each stop a copy, which leaves nothing. Meanwhile the window works."""
    console = shell(m)
    f = at_work(m)
    pick(m, "HUGE.BIN")
    control(m, COPY)
    for how in ("Cancel", "Escape", "a folder", "the close box"):
        if how == "a folder":
            pick(m, "LOTS")
            control(m, COPY)
        control(m, PASTE)
        settle(m, 1)
        f = Files(m)
        name = "LOTS" if how in ("a folder", "the close box") else "HUGE.BIN"
        assert f.status.startswith(f"Copying {name}   ") and "KB" in f.status, (how, f.status)
        if how == "Cancel":  # what is copied is still being copied after another folder was shown
            f = Files(m)
            click(m, *f.button("up"))
            settle(m, 1)
            f = Files(m)
            assert f.path == "/" and f.status.startswith(f"Copying {name} "), vars(f)
        if how == "Cancel":
            click(m, X + WIDTH - 44, Y + 512 - 12)
            settle(m, 2)
            go(m, "/WORK")
        elif how in ("Escape", "a folder"):
            for _ in range(6):  # the later ones come while what was made is taken away
                key(m, ESCAPE)
        else:
            click(m, X + WIDTH - 12, Y - 8)
        settle(m, 3)
        if how == "the close box":
            assert running(m) == 0
        else:
            f = Files(m)
            assert not f.status.startswith("Copying") and not {"HUGE 2.BIN", "LOTS 2"} & set(f.names), (how, vars(f))
    sound(m, console)


def stopping_after(disk):
    assert content(disk, "/WORK/HUGE.BIN") == BIG * 15
    assert not {"HUGE 2.BIN", "LOTS 2"} & set(names(disk, "/WORK")), names(disk, "/WORK")
    assert len(names(disk, "/WORK/LOTS")) == 40


CHECKS = {"folders": (None, folders, folders_after, None), "renaming": (None, renaming, renaming_after, None),
          "copying": (None, copying, copying_after, None), "moving": (None, moving, moving_after, None),
          "protected": (None, protected, None, None), "full": (full_disk, full, full_after, None),
          "other_disk": (None, other_disk, None, second_disk), "stopping": (stop_disk, stopping, stopping_after, None)}

if __name__ == "__main__":
    for check in sys.argv[1:] or CHECKS:
        run(CHECKS, check)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
