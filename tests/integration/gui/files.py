# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""The file explorer (/BIN/FILES, system/files) on the V2 desktop: its one window, the tree, the list, ways
to get about, and opening each kind of file."""

import sys
from pathlib import Path

from files_disk import put, run, shell
from files_window import (ARROW, BACKSPACE, DOWN, END, ENTER, UP, WIDTH, X, Y, Ask, Files, act, answer, choose, click,
                          double, go, key, motion, open_files, running, settle)
from about import disk_tool
from menus import ESCAPE, command, gui_log, park, text
from props_window import props
from window_room import borrowed

DESK = "/HOME/USER/DESKTOP/"
TOP = ["BIN", "DEMO", "HOME", "LISP", "MUSIC", "SRC", "SYS", "WORK", "README.TXT"]


def browse(m):
    f = open_files(m)
    assert f.path == "/" and f.names == TOP and f.status.startswith(" " * 40), vars(f)
    assert f.tree == [(0, "Disk")] + [(1, name) for name in TOP[:-1]] + [(0, "Trash")], f.tree
    settle(m, 1)
    kinds = {name: kind for name, kind, _ in Files(m).rows}
    assert kinds["BIN"] == "Folder" and kinds["README.TXT"] == "Document", kinds
    # The icon brings the same window back, also when it was minimised.
    click(m, X + WIDTH - 60, Y - 8)
    park(m)
    f = open_files(m)
    assert running(m) == 1 and f.names == TOP, (running(m), vars(f))
    # The tree: a folder opens in it by its box and shows by its name.
    click(m, *f.twist("WORK"))
    settle(m, 1)
    f = Files(m)
    at = f.tree.index((1, "WORK"))
    assert f.path == "/" and f.tree[at + 1:at + 3] == [(2, "MIX"), (2, "TO")], f.tree
    click(m, *f.node("MIX"))
    settle(m, 1)
    f = Files(m)
    assert f.path == "/WORK/MIX" and f.names == ["IN", "A.TXT"], vars(f)
    # Shutting the folder that holds the one shown shows that folder.
    click(m, *f.twist("WORK"))
    settle(m, 1)
    f = Files(m)
    assert f.path == "/WORK" and (2, "MIX") not in f.tree, vars(f)
    for name, path in (("back", "/WORK/MIX"), ("back", "/"), ("forward", "/WORK/MIX"), ("up", "/WORK"), ("up", "/"),
                       ("back", "/WORK")):
        click(m, *Files(m).button(name))
        park(m)
        settle(m, 1)
        assert Files(m).path == path, (name, path, Files(m).path)


def keys(m):
    open_files(m)
    for _ in range(8):
        key(m, ARROW["down"])
    settle(m, 1)
    f = Files(m)
    assert f.status.startswith("WORK   Folder, 8 items"), f.status
    key(m, ENTER)
    settle(m, 1)
    assert Files(m).path == "/WORK"
    key(m, BACKSPACE)
    settle(m, 1)
    f = Files(m)
    assert f.path == "/" and f.status.startswith("WORK "), vars(f)  # the folder it came from is chosen
    key(m, END)
    settle(m, 1)
    assert Files(m).status.startswith("README.TXT   Document, "), Files(m).status
    # In the tree, Right and Left open and shut, and Up and Down show each folder.
    click(m, *Files(m).node("WORK"))
    settle(m, 1)
    key(m, ARROW["right"])
    settle(m, 1)
    assert (2, "MIX") in Files(m).tree, Files(m).tree
    key(m, ARROW["down"])
    settle(m, 1)
    assert Files(m).path == "/WORK/MIX", Files(m).path
    key(m, ARROW["left"])  # it is shut, so to the folder that holds it
    settle(m, 1)
    assert Files(m).path == "/WORK", Files(m).path


def typed_paths(m):
    open_files(m)
    for path, shown in (("/work/mix", "/WORK/MIX"), ("in/", "/WORK/MIX/IN"), ("../..//to/./", "/WORK/TO"), ("/", "/")):
        assert go(m, path).path == shown, (path, Files(m).path)
    f = go(m, "/WORK/B.TXT")
    assert f.path == "/WORK" and f.status.startswith("B.TXT   Document, 7 bytes"), vars(f)
    f = go(m, "/WORK/NONE")
    ask = Ask(m)
    assert ask.lines == ["Cannot show NONE", "It is no longer there."], vars(ask)
    answer(m, "OK")
    assert Files(m).path == "/WORK", vars(Files(m))


def sorting(m):
    open_files(m)
    f = go(m, "/WORK")
    settle(m, 2)
    f = Files(m)
    by_name = ["MIX", "TO", "A name of exactly forty charact", "A.TXT", "B.TXT", "BIG.BIN", "DATA.BIN", "GAME.BAS"]
    assert f.names == by_name, f.names
    assert [row[1:] for row in f.rows[2:]] == [("Document", "5"), ("Document", "6"), ("Document", "7"),
                                               ("Data", "200,000"), ("Data", "5,120"), ("BASIC program", "11")], f.rows
    head = f.y + 51
    click(m, f.x + 700, head)
    settle(m, 1)
    assert Files(m).names == ["TO", "MIX"] + by_name[2:4] + ["B.TXT", "GAME.BAS", "DATA.BIN", "BIG.BIN"], Files(m).names
    click(m, f.x + 700, head)
    settle(m, 1)
    assert Files(m).names[2:4] == ["BIG.BIN", "DATA.BIN"], Files(m).names
    click(m, f.x + 540, head)
    settle(m, 1)
    assert Files(m).names[2] == "GAME.BAS", Files(m).names
    click(m, f.x + 300, head)
    settle(m, 1)
    assert Files(m).names == by_name, Files(m).names


def outside(m):
    """What another program does shows within about a second."""
    console = shell(m)
    open_files(m)
    f = go(m, "/WORK")
    click(m, *f.spot("B.TXT"))
    m.tool("console_send", id=console, text="cp /WORK/A.TXT /WORK/AA.TXT\n")
    settle(m, 3)
    f = Files(m)
    assert "AA.TXT" in f.names and f.status.startswith("B.TXT "), vars(f)
    m.tool("console_send", id=console, text="mkdir /WORK/MIX/NEW\n")
    settle(m, 2)
    go(m, "/WORK/MIX/NEW")
    m.tool("console_send", id=console, text="rm /WORK/MIX/NEW\n")
    settle(m, 3)
    f = Files(m)
    assert f.path == "/WORK/MIX" and f.names == ["IN", "A.TXT"], vars(f)


def many_disk(disk):
    disk_tool(disk, "mkdir", "/MANY")
    for i in range(1100):
        put(disk, f"/MANY/N{i:04}", b"")
    path = "/DEEP"
    while path.count("/") <= 15:
        disk_tool(disk, "mkdir", path)
        path += "/D"


def many(m):
    open_files(m)
    f = go(m, "/MANY")
    assert f.names[0] == "N0000" and "1,024 of 1,100 items" in f.status, vars(f)
    key(m, END)
    settle(m, 1)
    assert Files(m).names[-1].startswith("N"), Files(m).names
    deep = "/DEEP" + "/D" * 14
    f = go(m, deep)
    assert f.path == deep and f.names == [], vars(f)


def opening_disk(disk):
    put(disk, "/WORK/ART.PX", Path("examples/gui/HERO.PX").read_bytes())
    put(disk, "/WORK/SONG ONE.MOD", b"no song")
    put(disk, "/WORK/GAME.BAS", b'10 PRINT "from basic"\n')
    disk_tool(disk, "mkdir", "/HOME/USER")
    disk_tool(disk, "mkdir", DESK[:-1])
    put(disk, DESK + "DEMOS.OBJ", b"ID=demos\nCLASS=folder\nNAME=Demos\nICON=files\nTARGET=/DEMO\n")
    put(disk, DESK + "FILES.OBJ", b"ID=files\nCLASS=folder\nNAME=Files\nICON=files\nTARGET=/BIN\n")
    put(disk, DESK + "PIXEL.OBJ", b"ID=pixel\nCLASS=program\nNAME=Pixel\nICON=paint\nTARGET=/BIN/PIXEL\n")


def started(m, folder, name, *programs):
    """Opens name from folder with a double click. The icon brings the window back over what that opened."""
    before = [running(m, program) for program in programs]
    open_files(m)
    f = go(m, folder)
    double(m, *f.spot(name))
    for _ in range(10):
        settle(m, 1)
        after = [running(m, program) for program in programs]
        if after == [n + 1 for n in before]:
            break
    assert after == [n + 1 for n in before], (name, before, after, gui_log(m)[-4:], Ask(m).lines)


def opening(m):
    f = open_files(m)
    assert f.path == "/BIN", f.path  # an existing disk's object says where
    act(m, motion(60, 68), DOWN, UP, DOWN, UP)
    settle(m, 3)
    f = Files(m)
    assert running(m) == 1 and f.path == "/DEMO", (running(m), f.path)
    started(m, "/WORK", "ART.PX", "PIXEL")
    started(m, "/WORK", "A.TXT", "EMACS", "TERM")
    shows(m, "first")
    started(m, "/WORK", "GAME.BAS", "TERM")
    shows(m, "from basic")  # BASIC itself runs for half a second, too short to look for its task
    started(m, "/WORK", "SONG ONE.MOD", "TERM")
    shows(m, "modplay: invalid or truncated MOD")  # it was given the file
    started(m, "/BIN", "ABOUT", "ABOUT")
    started(m, DESK, "PIXEL.OBJ", "PIXEL")
    open_files(m)
    f = go(m, "/WORK")
    double(m, *f.spot("DATA.BIN"))
    assert Ask(m).lines[0] == "No program opens DATA.BIN.", vars(Ask(m))
    answer(m, "OK")
    choose(m, "DATA.BIN", "Open as Text")
    settle(m, 3)
    assert running(m, "EMACS") == 2, gui_log(m)[-4:]


def shows(m, text):
    """A console shows text, once the program that was opened has started."""
    for _ in range(20):
        lines = [m.tool("console_cells", id=c["id"])["lines"] for c in m.tool("console_list")["consoles"]]
        if any(text in line for console in lines for line in console):
            return
        settle(m, 1)
    raise AssertionError((text, [line for console in lines[1:] for line in console if line]))


def properties(m):
    open_files(m)
    go(m, "/WORK")
    choose(m, "BIG.BIN", "Properties...")
    ask = Ask(m)
    assert ask.title == "Properties" and ask.lines == ["Name    BIG.BIN", "Kind    Data", "Size    200,000 bytes",
                                                       "Path    /WORK/BIG.BIN"], vars(ask)
    key(m, ENTER)
    settle(m, 1)
    choose(m, "MIX", "Properties...")
    assert Ask(m).lines == ["Name    MIX", "Kind    Folder", "Path    /WORK/MIX"], vars(Ask(m))
    key(m, ENTER)
    go(m, DESK)
    choose(m, "PIXEL.OBJ", "Properties...")
    settle(m, 2)
    window = props(m)
    assert window and window.facts["File"] == DESK + "PIXEL.OBJ" and running(m, "PROPS") == 1, gui_log(m)[-4:]


def full_desktop(m):
    """With no window left, a file says so and stays closed, and the icon still brings Files back."""
    open_files(m)
    for _ in range(10):
        command(m, "shell")
        settle(m, 2)
    open_files(m)
    f = go(m, "/WORK")
    double(m, *f.spot("A.TXT"))
    ask = Ask(m)
    assert ask.lines == ["Cannot open A.TXT.", "Close a window first."], vars(ask)
    answer(m, "OK")
    assert running(m, "EMACS") == 0


def commands(m):
    """The same commands from the Run box and the top bar."""
    command(m, "files /DEMO/LISP")
    settle(m, 3)
    f = Files(m)
    assert running(m) == 1 and f.path == "/DEMO/LISP", (running(m), vars(f), gui_log(m)[-3:])
    command(m, "files /WORK")
    settle(m, 3)
    f = Files(m)
    assert running(m) == 1 and f.path == "/WORK", vars(f)
    click(m, *f.spot("B.TXT"))
    bar(m, "Edit", "Copy")
    bar(m, "Edit", "Paste")
    assert "B 2.TXT" in Files(m).names, vars(Files(m))
    bar(m, "View", "By Size")
    assert Files(m).names[2] == "BIG.BIN" or Files(m).names[-1] == "BIG.BIN", vars(Files(m))
    bar(m, "File", "New Folder...")
    assert Ask(m).title == "New Folder", vars(Ask(m))
    key(m, ESCAPE)
    bar(m, "File", "Close")
    assert running(m) == 0


def bar(m, title, item):
    """Chooses item from the menu title in the top line."""
    line = text(m, 0, 0, 40)
    click(m, 8 * line.index(title + " ") + 8, 8)
    for row in range(1, 30):
        at = text(m, 0, row, 60).find(item)
        if at >= 0:
            click(m, 8 * at + 8, 16 * row + 8)
            settle(m, 1)
            return
    raise AssertionError((title, item, [text(m, 0, row, 60) for row in range(16)]))


def themes(m):
    console = shell(m)
    open_files(m)
    f = go(m, "/WORK")
    settle(m, 2)
    rows = Files(m).rows
    for theme in ("WORK", "FRIENDLY"):
        command(m, f"theme {theme}")
        settle(m, 2)
        f = Files(m)
        assert f.rows == rows and f.path == "/WORK", (theme, vars(f))
    m.tool("console_send", id=console, text="/DEMO/AFTERGLOW\n")
    borrowed(m)
    settle(m, 6)
    f = Files(m)
    assert f.rows == rows and f.path == "/WORK", vars(f)


CHECKS = {"browse": (None, browse, None, None), "keys": (None, keys, None, None),
          "typed": (None, typed_paths, None, None), "sorting": (None, sorting, None, None),
          "outside": (None, outside, None, None), "many": (many_disk, many, None, None),
          "opening": (opening_disk, opening, None, None), "properties": (opening_disk, properties, None, None),
          "full_desktop": (None, full_desktop, None, None), "themes": (None, themes, None, None),
          "commands": (None, commands, None, None)}

if __name__ == "__main__":
    for check in sys.argv[1:] or CHECKS:
        run(CHECKS, check)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
