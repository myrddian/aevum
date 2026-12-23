# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""CREATE on the V2 desktop: the studio's frame, its resizing and its quit prompt, and real C, HolyC32
and native Lisp games imported, built, played and reopened."""

from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import sys

from lisp_demos import Machine
from create_screen import (BODY, CTRL, ENTER, ESCAPE, F5, KEY_S, RIGHT, SHELL, Desk, bar_text, chars, key, motion,
                           tap)
from create_frame import DIVIDER, colours, first, measure, placed, studio_layout
from create_output import (build_error_jump, foreign_diag, output_fixtures, run_fails_to_output)
from create_code import (code_clamp, code_click_caret, code_goto, code_keys, code_scroll, code_scroll_end,
                         code_work_theme, edit_starter, ROW, VIEW_Y)
from create_views import GEMS, art_views, map_paint, type_path

IMAGE = "build/compat/default.img"
# Title columns of the global bar, and the rows of the items used in their drop-downs.
FILE, VIEW, PROJECT, BUILD = 8, 18, 23, 31
QUIT_ROW, IMPORT_ROWS, CLEAR_ROW = 8, {"PIXEL.SPR": 1, "T.TIL": 2, "M.MUS": 3}, 4


def fixtures(folder, disk):
    sprite = struct.pack("<4sIII8B", b"SPR1", 8, 1, 7, 3, *([0] * 7)) + bytes([11]) * 64 + bytes(128)
    song = struct.pack("<4sIII", b"MUS1", 120, 1, 0) + bytes([0, 1, 2, 3, 12, 0, 0, 0])
    song += bytes([69, 1, 1, 1]) * 4 + bytes(240)
    for path, data in [("PIXEL.SPR", sprite), ("T.TIL", bytes([0xcc]) * 32), ("M.MUS", song)]:
        (folder / path).write_bytes(data)
        subprocess.run(["build/aevum-disk", disk, "put", folder / path, "/WORK/" + path], check=True)


def launch(desk, command):
    desk.wait(lambda: desk.lines(SHELL)[-1:] == ["/>"], "the shell to start")
    desk.m.tool("console_send", id=SHELL, text=command + "\n")
    desk.wait(lambda: "CREATE" in desk.tasks() and bar_text(desk, 1, 6) == "Create", "the studio's menus")
    desk.step(2)


def quit_studio(desk):
    desk.menu(FILE, QUIT_ROW)
    desk.wait(lambda: "CREATE" not in desk.tasks(), "CREATE to quit")
    desk.wait(lambda: desk.lines(SHELL)[-1] == "/>", "the shell prompt")


class Studio(Desk):
    def import_file(self, path):
        """Project > Import: the file dialog opens on /WORK, and the path typed after it is taken
        with Enter."""
        self.menu(PROJECT, IMPORT_ROWS[path])
        type_path(self, "/" + path)
        self.act(*tap(ENTER), ticks=2)

    def play(self, command="", win=False):
        if command:
            self.m.tool("console_send", id=SHELL, text=command + "\n")
        else:
            self.act(*tap(F5))
        for _ in range(18):
            self.m.step(50_000_000)
            if self.m.tool("video_inspect")["width"] == 640 and self.rgb(48, 48) == "00e436":
                break
        self.m.step(25_000_000)
        # The imported sprite is the hero. The edit to x starts it on cell (2, 1), one step right of
        # the starter's, next to the first gem. The imported tiles replace tile 1, the wall, which
        # was also painted on cell (2, 2).
        assert self.rgb(80, 48) == "00e436", (self.rgb(80, 48), self.lines(SHELL)[-4:])
        assert self.rgb(48, 48) == "1d2b53", self.rgb(48, 48)
        assert self.rgb(16, 16) == "29adff", self.rgb(16, 16)
        assert self.rgb(80, 80) == "29adff", self.rgb(80, 80)
        assert self.m.tool("sound_inspect")["voices"][0]["freq"] == 167392
        # The next cell holds the gem, whose pickup plays an effect.
        self.push(*tap(RIGHT))
        self.m.step(12_000_000)
        assert self.rgb(112, 48) == "00e436"
        assert self.rgb(80, 48) == "1d2b53"
        assert self.m.tool("sound_inspect")["voices"][4]["freq"]
        if win:
            # The other gems were painted over, so this one wins and the banner shows.
            banner = self.m.tool("frame_read", x=292, y=232, w=56, h=16)["rows"]
            assert any("ffec27" in row.lower() for row in banner), banner[6]
        self.push(0x07000071)
        self.m.step(45_000_000)
        assert "PLAY" not in self.tasks() or command, self.tasks()

    def run(self, lang):
        launch(self, "create test " + lang)
        if lang == "c":
            art_views(self)
        else:
            for path in ("PIXEL.SPR", "T.TIL", "M.MUS"):
                self.import_file(path)
        edit_starter(self, lang)
        map_paint(self, lang)
        print("PASS map_paint")
        self.play(win=lang == "hc")
        assert "CREATE" in self.tasks()
        self.wait(lambda: self.m.tool("video_inspect")["width"] == 1024, "the desktop back")
        quit_studio(self)
        launch(self, "create test")
        quit_studio(self)
        if lang == "c":
            self.play("/WORK/TEST/PLAY")
        elif lang == "lisp":
            self.play("/SYS/LIB/LISPCART /WORK/TEST")
        self.wait(lambda: self.lines(SHELL)[-1] == "/>", "the shell after the game")


def saved(folder, dst, lang):
    source = "GAME." + ("LSP" if lang == "lisp" else lang.upper())
    for name in (source, "WORLD.DAT"):
        subprocess.run(["build/aevum-disk", dst, "get", "/WORK/TEST/" + name, folder / name], check=True)
    assert ("*x* 2)" if lang == "lisp" else "x = 2,") in (folder / source).read_text()
    world = (folder / "WORLD.DAT").read_bytes()
    # The painted map, the tiles from tile 1 (and in C tile F), the hero's first frame and the score
    # went into WORLD.DAT.
    assert world[4 + 2 * 20 + 2] == 1 and world[4 + 2 * 20 + 4] == 0 and world[4 + 3 * 20 + 4] == 1
    assert all(world[4 + y * 20 + x] == (0 if lang == "hc" else 2) for x, y in GEMS)
    assert world[4 + 300 + 64:4 + 300 + 128] == bytes([12]) * 64
    if lang == "c":
        assert world[4 + 300 + 15 * 64:4 + 300 + 16 * 64] == bytes([12]) * 64
    assert world[4 + 300 + 1024 + 16:4 + 300 + 1024 + 80] == bytes([11]) * 64
    assert world[-280:-276] == b"MUS1"


def test(lang):
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        src, dst = folder / "in.img", folder / "out.img"
        shutil.copyfile(IMAGE, src)
        fixtures(folder, src)
        with Machine("build/aevum-mcp", "build/kernel.c32n", src, "--graphics", "v2", "--disk-out", dst) as m:
            Studio(m).step(8)
            Studio(m).run(lang)
        saved(folder, dst, lang)
        print("CREATE", lang, "passed")


def prompt_text(desk, where, label, below=False):
    """Where label is drawn within 120 pixels across and 60 up or down of the body's centre, where
    the save prompt sits, or with below only from 10 pixels below the centre, where its buttons are."""
    x, y, w, h = where
    top = y + h // 2 + (10 if below else -60)
    return desk.find(label, x + w // 2 - 120, top, 240, y + h // 2 + 60 - top)


def studio_commands(desk):
    """View > Split moves the shown document to a second Tabs beside the first. New Project asks to
    save the edits first, then opens the named project in a window of its own."""
    x, y, w, h = BODY
    docs_x = x + first(w, 200) + DIVIDER
    second = docs_x + first(x + w - docs_x, 500) + DIVIDER
    desk.menu(VIEW, 1)
    desk.step(6)
    assert desk.find("GAME.C", second, y + 28, 16, 8), "no GAME.C tab right of the split"
    desk.menu(FILE, 1)
    desk.act(*chars("other"), ticks=2)
    desk.act(*chars(" lisp"), ticks=2)
    desk.act(*tap(ENTER))
    desk.wait(lambda: prompt_text(desk, BODY, "Save changes to studio?"), "the save prompt", ticks=10)
    save = prompt_text(desk, BODY, "Save", below=True)
    desk.click(save[0] + 8, save[1] + 8, ticks=2)
    desk.wait(lambda: desk.find("other", x, y + 28, 64, 1), "the project other in the tree")
    desk.step(4)
    assert desk.find("GAME.LSP", docs_x, y + 28, 128, 8), "no GAME.LSP tab"


def broken_project(folder, disk):
    """/WORK/BROKEN: a GAME.C of 60 lines that cannot compile at line 50, and an empty world."""
    art = struct.pack("<II", 8, 0) + bytes(8 + 8 * 1024)
    world = b"WLD1" + bytes(300 + 16 * 64) + art * 4 + bytes(280)
    (folder / "GAME.C").write_text("".join("@\n" if n == 50 else "// line %d\n" % n for n in range(1, 61)))
    (folder / "WORLD.DAT").write_bytes(world)
    subprocess.run(["build/aevum-disk", disk, "mkdir", "/WORK/BROKEN"], check=True)
    for name in ("GAME.C", "WORLD.DAT"):
        subprocess.run(["build/aevum-disk", disk, "put", folder / name, "/WORK/BROKEN/" + name], check=True)


def failed_build(desk):
    """With the Output pane hidden, Build from the Build menu fails: the pane comes back, its Build
    tab listing the compiler's diagnostic for GAME.C and the summary Build failed, and the code view
    marks the error's line. Then the code view takes Enter on the diagnostic, clicks, keys and its
    ScrollBar."""
    launch(desk, "create BROKEN")
    desk.menu(VIEW, 3)
    desk.step(6)
    x, y, w, h = BODY
    output_y = y + 28 + first(h - 44, 780) + DIVIDER
    # Left of the code view's ScrollBar, whose track is in the bar's colour too.
    assert desk.pixel(x + w - 20, output_y + 21) != desk.pixel(x + w - 2, y + 2), "Output still shown"
    desk.menu(BUILD, 1)
    desk.wait(lambda: "CC" not in desk.tasks(), "the compiler to finish", ticks=60)
    # Park the pointer, which the toolbar check would otherwise count over a button.
    desk.act(motion(900, 300), ticks=8)
    placed(desk, *BODY)
    list_x, list_y = x + first(w, 200) + DIVIDER + 18, output_y + 22
    assert desk.find("GAME.C", list_x, list_y, 1, 64), "no diagnostic for GAME.C"
    assert desk.find("Build failed", list_x, list_y, 1, 128), "no Build failed summary"
    rows = (output_y - DIVIDER - VIEW_Y) // ROW
    code_goto(desk, list_x, list_y, rows)
    print("PASS code_goto")
    build_error_jump(desk, list_x, list_y, rows)
    print("PASS build_error_jump")
    code_click_caret(desk)
    print("PASS code_click_caret")
    code_keys(desk)
    print("PASS code_keys")
    code_clamp(desk)
    print("PASS code_clamp")
    code_scroll(desk, output_y, rows)
    print("PASS code_scroll")
    code_scroll_end(desk, output_y, rows)
    print("PASS code_scroll_end")
    run_fails_to_output(desk)
    print("PASS run_fails_to_output")
    quit_studio(desk)


def foreign_diagnostics(desk):
    """Diagnostics that name an included file, LIBC.O, or carry no line, a Lisp error, do nothing."""
    launch(desk, "create FOREIGN")
    foreign_diag(desk, "LIBC.O")
    quit_studio(desk)
    launch(desk, "create LISPBAD")
    foreign_diag(desk, "GAME.LSP", run=True)
    quit_studio(desk)


def quit_prompts(desk, where):
    """Escape no longer quits. With an edit pending, Quit asks Save, Discard or Cancel: Cancel keeps
    the studio and Discard ends it."""
    desk.act(key(CTRL), *tap(KEY_S), key(CTRL, False), ticks=2)
    desk.act(*tap(ESCAPE), ticks=2)
    assert "CREATE" in desk.tasks(), desk.tasks()
    desk.menu(PROJECT, CLEAR_ROW)
    desk.menu(FILE, QUIT_ROW)
    words = {word: prompt_text(desk, where, word) for word in ("Save changes to other?", "Discard")}
    for word in ("Save", "Cancel"):
        words[word] = prompt_text(desk, where, word, below=True)
    assert all(words.values()), words
    desk.click(words["Cancel"][0] + 8, words["Cancel"][1] + 8, ticks=2)
    assert "CREATE" in desk.tasks() and not desk.find("Discard", *words["Discard"], 1, 1)
    desk.menu(FILE, QUIT_ROW)
    desk.click(words["Discard"][0] + 8, words["Discard"][1] + 8, ticks=2)
    desk.wait(lambda: "CREATE" not in desk.tasks(), "Discard to end CREATE")


def shrink(desk, title, status, w, h):
    """Sizes the window by [#], 96 to 72 pixels from its right edge, to about w by h. A drag of [#]
    takes from the height only as far as the pointer can go up, and a window can move down only as far
    as it fits above the taskbar, so the two alternate."""
    x, y, now_w, now_h = measure(desk, title, status)
    for _ in range(8):
        desk.drag((x + now_w - 84, y - 8), (x + w - 84, max(1, y - 8 - now_h + h)))
        x, y, now_w, now_h = measure(desk, title, status)
        if now_h <= h + 8:
            return x, y, now_w, now_h
        desk.drag((x + 200, y - 8), (x + 200, y - 8 + now_h - h))
        x, y, now_w, now_h = measure(desk, title, status)
    raise AssertionError(("no room to shrink", x, y, now_w, now_h))


def studio_resize(desk):
    """The sizing control shrinks the window to about 700 x 450, zoom fills the desktop and restore
    brings it back, and a shrink past the least size stops at 640 x 400. The desktop sizes a body in
    whole 8 x 16 cells. Each time the toolbar, tree, tabs, Output pane and status line are placed
    again within the window."""
    title, status = colours(desk)
    small = shrink(desk, title, status, 700, 450)
    x, y, w, h = small
    assert abs(w - 700) <= 8 and abs(h - 450) <= 16, small
    placed(desk, *small)
    desk.click(x + w - 36, y - 8, ticks=2)
    zoomed = (0, 32, 1024, 720)  # the whole desktop, down to the taskbar on the screen's last row
    assert measure(desk, title, status) == zoomed, measure(desk, title, status)
    placed(desk, *zoomed)
    desk.click(zoomed[2] - 36, zoomed[1] - 8, ticks=2)
    assert measure(desk, title, status) == small, measure(desk, title, status)
    placed(desk, *small)
    desk.drag((x + w - 84, y - 8), (x + w - 84 - 300, max(1, y - 8 - 200)))
    least = measure(desk, title, status)
    assert least == (x, y, 640, 400), least
    placed(desk, *least)
    return least


def broken_image(folder):
    disk = folder / "studio.img"
    shutil.copyfile(IMAGE, disk)
    broken_project(folder, disk)
    output_fixtures(folder, disk, (folder / "WORLD.DAT").read_bytes())
    return disk


def studio():
    with tempfile.TemporaryDirectory() as tmp, Machine("build/aevum-mcp", "build/kernel.c32n",
                                                       broken_image(Path(tmp)), "--graphics", "v2",
                                                       "--disk-volatile") as m:
        desk = Desk(m)
        desk.step(8)
        launch(desk, "create studio")
        studio_layout(desk)
        print("PASS studio_layout")
        code_work_theme(desk)
        print("PASS code_work_theme")
        studio_commands(desk)
        print("PASS studio_commands")
        where = studio_resize(desk)
        print("PASS studio_resize")
        quit_prompts(desk, where)
        print("PASS quit_prompts")
        failed_build(desk)
        print("PASS failed_build")
        foreign_diagnostics(desk)
        print("PASS foreign_diag")
    print("CREATE studio: global menus, toolbar, tree, resizing, the quit prompt and a failed build passed")


def desktop_game():
    """The desktop's CREATE icon opens Gem Run; F5 lends the display to the game and Q or Escape
    returns it to the studio, whose Quit gives the shell back its focus."""
    with Machine("build/aevum-mcp", "build/kernel.c32n", IMAGE, "--graphics", "v2", "--disk-volatile") as m:
        desk = Desk(m)
        desk.step(8)
        desk.click(60, 388, ticks=3)
        desk.wait(lambda: "CREATE" in desk.tasks() and bar_text(desk, 1, 6) == "Create", "CREATE from its icon")
        consoles = len(m.tool("console_list")["consoles"])
        for quit_keys in ([0x01010014, 0x07000071, 0x01000014], tap(ESCAPE)):
            desk.push(*tap(F5))
            for _ in range(18):
                m.step(25_000_000)
                if m.tool("video_inspect")["width"] == 640:
                    break
            assert m.tool("video_inspect")["width"] == 640, desk.lines(1)[-4:]
            assert "PLAY" in desk.tasks(), desk.lines(1)[-4:]
            loan = next(s for s in reversed(desk.lines(1)) if s.startswith("GUI lent "))
            desk.push(*quit_keys)
            m.step(50_000_000)
            assert "PLAY" not in desk.tasks() and "CREATE" in desk.tasks(), desk.lines(1)[-4:]
            assert loan.replace("lent", "returned") in desk.lines(1), desk.lines(1)[-4:]
            desk.step(2)
            assert m.tool("video_inspect")["width"] == 1024
            placed(desk, *BODY)
            assert len(m.tool("console_list")["consoles"]) == consoles
        desk.menu(FILE, QUIT_ROW)
        desk.wait(lambda: "CREATE" not in desk.tasks(), "CREATE to quit")
        assert desk.lines(1)[-1] == "GUI focus 1", desk.lines(1)[-4:]
        print("CREATE desktop: Gem Run returned on Q and Escape, studio closed and shell regained focus")


if __name__ == "__main__":
    for language in sys.argv[1:] or ("c", "hc", "lisp"):
        if language == "desktop":
            desktop_game()
        elif language == "studio":
            studio()
        elif language == "input":
            import create_input
            create_input.main()
        else:
            test(language)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
