# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""The Properties window (/BIN/PROPS, system/props) of a desktop object on the compact V2 desktop. Its rows
are read back from the raster for every kind of object, a broken one included. A new name and icon show on
the desktop and are there after a restart. Cancel, Escape and the close box drop what was edited. An object
changed elsewhere is shown afresh, or refuses Save when it was edited here too, and one that is gone leaves
only Cancel. A full disk changes nothing. One window is kept for each object, also with twelve open. It
follows a theme change and comes back after a full-screen program. A guest program (entry_client.c) tries
what the desktop must refuse. The menu that opens it has its own test, object_menu.py."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from about import disk_tool, shell_lines, shell_run  # noqa: E402
from desk_shell import boot_shell  # noqa: E402
from lisp_demos import Machine  # noqa: E402
from compact_bench import CLOCK, DOWN, IMAGE, UP, motion, send, settle  # noqa: E402
from menus import ENTER, ESCAPE, act, char, click, command, gui_log, park, tap, text  # noqa: E402
from props_window import menu_at, props  # noqa: E402
from window_room import borrowed  # noqa: E402

BUILD = Path("build")
DESK = "/HOME/USER/DESKTOP/"
RIGHT = [0x03010003, 0x03000003]
BACKSPACE = 42
PIXEL, MUSIC = 2, 3  # places in the icon column, and in the window's row of icons
NOTE_END = 123


def place(i):
    return 60, 68 + 80 * i


def ask(m, i, count=4):
    """Chooses Properties... from the menu of object i of the page."""
    x, y = place(i)
    act(m, motion(x, y), *RIGHT)
    menu = menu_at(m, x, y, count)
    click(m, *menu.at["Properties..."])
    park(m)


def opened(m, i, count=4):
    ask(m, i, count)
    settle(m, 2)
    window = props(m)
    assert window, gui_log(m)[-6:]
    return window


def running(m, name="PROPS"):
    return [t["name"] for t in m.tool("task_list")["tasks"]].count(name)


def closed(m, how):
    settle(m, 1)
    assert not props(m) and running(m) == 0, (how, running(m), gui_log(m)[-4:])


def escape(m):
    act(m, *tap(ESCAPE), char("\x1b"))


def typed(m, line):
    """In parts that the machine's input queue has room for."""
    for i in range(0, len(line), 8):
        act(m, *[char(c) for c in line[i:i + 8]])


def erase(m, count):
    for _ in range(count):
        act(m, *tap(BACKSPACE))


def label(m, i):
    """The desktop's own label under object i."""
    return text(m, 2, 6 + 5 * i, 11).strip()


def shows_and_edits(m):
    window = opened(m, PIXEL)
    assert window.facts == {"Kind": "Program", "Opens": "/BIN/PIXEL", "ID": "pixel", "File": DESK + "PIXEL.OBJ"}
    assert window.name == "Pixel" and window.icon == [2] and not window.message, vars(window)
    # Save is off until something changes, so this press and Return do nothing.
    click(m, *window.button("Save"))
    act(m, *tap(ENTER), char("\r"))
    settle(m, 1)
    assert running(m) == 1 and props(m)
    typed(m, " Art")
    click(m, *window.picture(MUSIC))
    park(m)
    window = props(m)
    assert window.name == "Pixel Art" and window.icon == [3], vars(window)
    for how in ("Cancel", "Escape", "the close box"):
        if how == "Cancel":
            click(m, *window.button("Cancel"))
        elif how == "Escape":
            escape(m)
        else:
            click(m, window.x + 444, window.y - 8)
        closed(m, how)
        assert label(m, PIXEL) == "Pixel", label(m, PIXEL)
        window = opened(m, PIXEL)
        assert window.name == "Pixel" and window.icon == [2], (how, vars(window))
        typed(m, "!")
    erase(m, 6)
    window = props(m)
    assert window.name == "" and window.message == "The name needs 1 to 40 plain characters", vars(window)
    typed(m, "A" * 41)
    window = props(m)
    assert window.message.startswith("The name needs"), vars(window)
    click(m, *window.button("Save"))
    settle(m, 1)
    assert running(m) == 1
    erase(m, 41)
    typed(m, "Brush = 100%")
    click(m, *window.picture(6))
    click(m, *window.button("Save"))
    park(m)
    closed(m, "Save")
    assert label(m, PIXEL) == "Brush = 100", label(m, PIXEL)
    window = opened(m, PIXEL)
    assert window.name == "Brush = 100%" and window.icon == [6], vars(window)
    click(m, *window.button("Open"))
    settle(m, 3)
    assert running(m, "PIXEL") == 1 and running(m) == 1


def kept(m):
    """After a restart from the disk that shows_and_edits wrote."""
    assert label(m, PIXEL) == "Brush = 100", label(m, PIXEL)
    window = opened(m, PIXEL)
    assert window.name == "Brush = 100%" and window.icon == [6], vars(window)
    assert window.facts["Opens"] == "/BIN/PIXEL" and window.facts["ID"] == "pixel", window.facts


KINDS = [
    # File, contents, then the menu's place, and the window's name, tray and facts.
    ("LINK.OBJ", "ID=link\nCLASS=shadow\nNAME=Link\nICON=odd\nTARGET=shell\n", "Link", "",
     {"Kind": "Shadow", "Points to": "Shell", "Opens": "/BIN/SHELL", "ID": "link"}),
    ("BAD.OBJ", "ID=oops\nCLASS=program\nTARGET=/BIN/PIXEL\n", "BAD.OBJ",
     "This object is broken: Malformed object", {"Kind": "Unknown", "ID": "None"}),
    ("LOST.OBJ", "ID=lost\nCLASS=shadow\nNAME=Lost\nICON=shell\nTARGET=nowhere\n", "Lost",
     "This object is broken: Missing target", {"Kind": "Shadow", "Points to": "nowhere", "Opens": "Nothing"}),
    ("SHELL2.OBJ", "ID=shell\nCLASS=console\nNAME=Two\nICON=shell\nTARGET=/BIN/SHELL\n", "Two", None, None),
    ("NOTE.TXT", "hello\n", "NOTE.TXT", "Its name and picture cannot be changed here",
     {"Kind": "Document", "Opens": DESK + "NOTE.TXT", "ID": "@NOTE.TXT"}),
]


def kinds_disk(disk):
    for path in ("/HOME/USER", "/HOME/USER/BIN", DESK[:-1]):
        disk_tool(disk, "mkdir", path)
    source = disk.with_name("object")
    objects = [("SHELL.OBJ", "ID=shell\nCLASS=console\nNAME=Shell\nICON=shell\nTARGET=/BIN/SHELL\n")]
    for name, data in objects + [(k[0], k[1]) for k in KINDS if k[0] != "SHELL2.OBJ"]:
        source.write_text(data)
        disk_tool(disk, "put", source, DESK + name)
    disk_tool(disk, "mkdir", DESK + "A folder with a long name of its own")


def kinds(m):
    i = 0
    for name, _, shown, tray, facts in KINDS:
        if facts is None:
            continue
        i += 1
        window = opened(m, i)
        assert window.name == shown and window.tray == tray and facts.items() <= window.facts.items(), vars(window)
        assert window.facts["File"] == DESK + name, window.facts
        # Only a shadow that works can be edited, and its own icon, which has no picture, is kept.
        assert window.icon == [], vars(window)
        typed(m, "x")
        click(m, *window.button("Save"))
        settle(m, 1)
        if name == "LINK.OBJ":
            closed(m, "Save")
            window = opened(m, i)
            assert window.name == "Linkx" and window.icon == [] and window.facts["Points to"] == "Shell", vars(window)
        assert props(m).name == window.name, vars(window)
        escape(m)
        closed(m, name)
    window = opened(m, i + 1)
    path = DESK + "A folder with a long name of its own"
    assert window.facts["File"] == "..." + path[-39:] and window.facts["Kind"] == "Folder", window.facts
    escape(m)
    # A press on a broken object's icon shows why, and so does its ID in the Run box.
    click(m, *place(2))
    park(m)
    settle(m, 2)
    assert props(m).tray.endswith("Malformed object")
    escape(m)
    closed(m, "Escape")
    command(m, "desktop link")
    settle(m, 2)
    assert props(m).name == "Linkx"


def entry(m, console, name, icon):
    """Another program changes Pixel. The keys go to the shell, whatever window has the focus."""
    m.tool("console_send", id=console, text=f"/BIN/ENTRY change {DESK}PIXEL.OBJ {name} {icon}\n")
    settle(m, 3)
    assert "ENTRY change 0" in shell_lines(m, console)[-3:], shell_lines(m, console)[-4:]


def changed_elsewhere(m):
    console = boot_shell(m.tool, lambda: settle(m, 1))
    printed = shell_run(m, console, f"/BIN/ENTRY check {DESK}MUSIC.OBJ")
    assert printed == ["ENTRY passed"], printed
    window = opened(m, PIXEL)
    entry(m, console, "Fresh", "logo")
    window = props(m)
    assert window.name == "Fresh" and window.icon == [6] and not window.message, vars(window)
    typed(m, "er")
    entry(m, console, "Other", "shell")
    window = props(m)
    assert window.name == "Fresher" and window.message == "It was changed elsewhere, so not saved", vars(window)
    click(m, *window.button("Save"))
    settle(m, 1)
    assert running(m) == 1 and label(m, PIXEL) == "Other", label(m, PIXEL)
    # With the edit taken back, it follows the object again.
    erase(m, 2)
    settle(m, 2)
    window = props(m)
    assert window.name == "Other" and window.icon == [0] and not window.message, vars(window)
    # The desktop has not seen this change yet, so it is Save that finds it.
    typed(m, "s")
    shell_run(m, console, f"cp {DESK}CREATE.OBJ {DESK}PIXEL.OBJ")
    click(m, *window.button("Save"))
    settle(m, 1)
    assert props(m).message == "It was changed elsewhere, so not saved", vars(props(m))
    shell_run(m, console, f"rm {DESK}PIXEL.OBJ")
    command(m, "desktop")
    settle(m, 2)
    window = props(m)
    assert window.message == "This object is no longer there", vars(window)
    for name in ("Open", "Save"):
        click(m, *window.button(name))
    settle(m, 1)
    assert running(m) == 1 and running(m, "PIXEL") == 0
    click(m, *window.button("Cancel"))
    closed(m, "Cancel when gone")


def one_window(m):
    """The same object's window is raised, also when minimised and with DESKTOP full, where another
    object's is refused."""
    first = opened(m, PIXEL)
    again = opened(m, PIXEL)
    assert running(m) == 1 and (again.x, again.y) == (first.x, first.y)
    act(m, motion(*place(PIXEL)), *RIGHT, *RIGHT)
    escape(m)
    for _ in range(10):
        command(m, "shell")
        settle(m, 2)
    click(m, first.x + 408, first.y - 8)
    park(m)
    ask(m, PIXEL)
    settle(m, 2)
    window = props(m)
    assert window and window.name == "Pixel" and running(m) == 1
    ask(m, MUSIC)
    note = "Close a window first"
    assert text(m, NOTE_END - len(note), 0, len(note)) == note, text(m, 80, 0, 43)
    assert running(m) == 1


def theme_and_loan(m):
    console = boot_shell(m.tool, lambda: settle(m, 1))
    window = opened(m, PIXEL)
    typed(m, "Y")
    for theme in ("WORK", "FRIENDLY"):
        command(m, f"theme {theme}")
        settle(m, 2)
        window = props(m)
        assert window.name == "PixelY" and window.icon == [2] and window.facts["Opens"] == "/BIN/PIXEL", vars(window)
    m.tool("console_send", id=console, text="/DEMO/AFTERGLOW\n")
    borrowed(m)
    settle(m, 6)
    window = props(m)
    assert window and window.name == "PixelY" and window.icon == [2], window and vars(window)


def full_disk(m):
    """On the disk that shows_and_edits wrote, filled since."""
    window = opened(m, PIXEL)
    typed(m, "Z")
    click(m, *window.button("Save"))
    settle(m, 2)
    window = props(m)
    assert window.message == "The disk is full. Nothing was changed", vars(window)
    escape(m)
    closed(m, "Escape")
    window = opened(m, PIXEL)
    assert window.name == "Brush = 100%" and window.facts["ID"] == "pixel", vars(window)


def no_program(m):
    """settle would stop at the GUI's own error line."""
    x, y = place(PIXEL)
    act(m, motion(x, y), *RIGHT)
    send(m, motion(*menu_at(m, x, y).at["Properties..."]), DOWN, UP)
    for _ in range(3):
        m.step(CLOCK)
    note = "could not start: /BIN/PROPS"
    assert text(m, NOTE_END - len(note), 0, len(note)) == note, text(m, 80, 0, 43)


def fill(disk):
    """Fills disk to its last cluster: a file of each size that fits, from the largest down."""
    data = disk.with_name("data")
    for bits in range(24, 8, -1):
        data.write_bytes(bytes(1 << bits))
        for i in range(2):
            subprocess.run([BUILD / "aevum-disk", disk, "put", data, f"/F{bits}{i}"], capture_output=True)


def run(check, disk, *options):
    with Machine(BUILD / "aevum-mcp", BUILD / "kernel.c32n", disk, *(options or ("--disk-volatile",)),
                 "--graphics", "v2") as m:
        settle(m, 8)
        check(m)
    print("PASS", check.__name__)


def editing(disk):
    """The disk that fills is one that has booted, as the first boot makes the desktop's objects."""
    saved = disk.with_name("saved.img")
    run(shows_and_edits, disk, "--disk-out", saved)
    run(kept, saved)
    fill(saved)
    run(full_disk, saved)


def windows(disk):
    run(one_window, disk)
    run(theme_and_loan, disk)
    disk_tool(disk, "rm", "/BIN/PROPS")
    run(no_program, disk)


def objects(disk):
    other = disk.with_name("other.img")
    shutil.copyfile(disk, other)
    disk_tool(disk, "put", BUILD / "entry-client", "/BIN/ENTRY")
    run(changed_elsewhere, disk)
    kinds_disk(other)
    run(kinds, other)


GROUPS = {"editing": editing, "windows": windows, "objects": objects}


def main():
    names = sys.argv[1:] or list(GROUPS)
    for name in names:
        with tempfile.TemporaryDirectory() as tmp:
            disk = Path(tmp) / "props.img"
            shutil.copyfile(IMAGE, disk)
            GROUPS[name](disk)
    print("V2 Properties window passed:", *names)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
