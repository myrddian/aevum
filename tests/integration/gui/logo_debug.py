# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Run one LOGO command on the stock disk before and after starting GUI."""

from pathlib import Path
import shutil
import subprocess
import tempfile

from logo import Logo, boot, key
from logo_keys import letters, use_theme


def check_binary(disk, name):
    subprocess.run(["build/aevum-disk", disk, "get", "/BIN/LOGO", name], check=True)
    assert name.read_bytes() == Path("build/programs/LOGO").read_bytes()


def glyphs(app, x, y):
    # Compare glyph masks across the inverted variable row and the detail line.
    rows = app.m.tool("frame_read", layer="raster", x=app.x+x, y=app.y+y, w=16, h=16)["rows"]
    bg = int(rows[0][:2], 16)
    return [pixel != bg for row in rows for pixel in bytes.fromhex(row)]


def turtle_pixel(app):
    # The opaque shell glyphs can cover retained Logo pixels on the raster.
    return app.m.tool("frame_read", x=app.x + 240, y=app.y + 162, w=1, h=1)["rows"][0]


def step(app):
    app.send(events=key(63), clocks=14_000_000)


def debug(app, base):
    # On V2 the desktop's shell is a TERM window, which passes the typed LOGO on once it has started.
    app.expect(240, 192, base + 11, tries=200)
    app.send(events=key(65))
    app.send(events=key(59))
    app.send('MAKE "SIDE 20\nREPEAT 4 [\nFD :SIDE\nRT 90\nMAKE "SIDE :SIDE + 10\n]\n')
    step(app)
    app.expect(5, 270, base + 12)
    app.expect(40, 270, base + 10)
    app.expect(277, 270, base + 10)
    old = glyphs(app, 376, 260)
    assert any(old)
    step(app)
    app.expect(5, 310, base + 12)
    app.expect(240, 172, base + 11)
    app.expect(277, 270, base + 1)
    step(app)
    app.expect(251, 172, base + 11)
    step(app)
    app.expect(277, 270, base + 10)
    app.expect(56, 330, base + 10)
    new = glyphs(app, 376, 260)
    assert old != new and old == glyphs(app, 116, 381) and new == glyphs(app, 164, 381)
    app.send(events=key(60))
    app.expect(277, 270, base + 7)
    app.expect(240, 190, base)
    app.click(428, 14)
    app.expect(277, 270, base + 10)
    app.send(events=key(62), clocks=35_000_000)
    app.expect(277, 270, base + 7)
    app.expect(220, 212, base + 11)
    app.expect(240, 172, base)
    app.quit()


def sample(app):
    # Step on a blank page borrows the spiral example. Stop and Back restore it.
    app.click(110, 428)
    app.expect(277, 270, 10)
    start = glyphs(app, 376, 260)
    for _ in range(4):
        step(app)
        # A turn paints intermediate frames and can sleep between them.
        # Wait for the debugger panel itself before sending another F6.
        app.expect(385, 5, 12)
    app.expect(56, 330, 10)
    app.expect(277, 270, 10)
    assert glyphs(app, 116, 381) == start
    assert glyphs(app, 376, 260) != start
    app.send(events=key(64))
    app.click(32, 16)
    app.expect(240, 192, 11)
    app.send("FOREVER []\n")
    app.send(events=key(62))
    app.expect(385, 5, 12)
    app.expect(277, 270, 1)
    app.send(events=key(64))
    app.send(events=key(41))
    app.send('MAKE "A 1 MAKE "B 2 MAKE "C 3 MAKE "D 4 MAKE "E 5 MAKE "F 6\n')
    app.send('MAKE "G 7')
    step(app)
    app.expect(277, 270, 10)
    app.send(events=key(78))
    app.expect(277, 270, 12)
    app.send(events=key(82))
    app.expect(277, 370, 12)
    app.send(events=key(64))
    app.send(events=key(41))


with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    # These two images are the outputs of plain make. Launch in the floating
    # shell, minimise the window and restore the same drawing from Logo's
    # desktop object, the seventh.
    for target in ("shell", "default"):
        check_binary("build/" + target + ".img", root / target)
    with boot("build/default.img", "--disk-out", str(root / "floating.img")) as machine:
        app = Logo(machine, "desktop")
        app.send("FD 30\n", clocks=25_000_000)
        app.expect(240, 162, 11)
        assert turtle_pixel(app) == "00e436"
        app.click(420, -8)
        assert turtle_pixel(app) == "1d2b53"
        app.click(60 - app.x, 548 - app.y)
        for _ in range(6):
            if turtle_pixel(app) == "00e436":
                break
            machine.step(5_000_000)
        assert turtle_pixel(app) == "00e436"
        assert sum(t["name"] == "LOGO" for t in machine.tool("task_list")["tasks"]) == 1
        app.quit()

    for target in ("system-v2", "gui-v2"):
        check_binary("build/" + target + ".img", root / target)
    disk = root / "session.img"
    for theme in (None, "FRIENDLY", "WORK"):  # full screen, then in a window of each theme
        shutil.copyfile("build/shell.img", disk)
        if theme:
            use_theme(disk, theme)
        with boot(disk) as machine:
            if theme:
                machine.step(50_000_000)
                machine.step(50_000_000)
                machine.tool("console_send", id=1, events=letters("GUI\n"))
                # WORK needs the alternate palette. FRIENDLY already has Logo's colours.
                debug(Logo(machine, "desktop", fresh=False), 240 if theme == "WORK" else 0)
            else:
                app = Logo(machine, "system")
                sample(app)
                debug(app, 0)
    print("Logo default images, shell and live GUI debugger passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
