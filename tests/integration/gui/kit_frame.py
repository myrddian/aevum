# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""A toolkit window draws its chrome with the theme's 16 roles and nothing else. CREATE, with the map
beside the code and the Output pane showing a build error, is read back from the displayed raster
(palette indices) under FRIENDLY and WORK, and every pixel of the window body outside the content
rectangles, the code view's text and the map's cells and swatches, must be one of the roles in
system/themes/NAME.THM. So must row 0, which the desktop draws: the global bar showing CREATE's menus
and the File drop-down's card in FRIENDLY, the frame bar in WORK, which has no global bar.
The exception is the toolbar icon atlas, whose bitmaps keep their workstation colours in every theme (spec/abi/libgui-v1.md): atlas colours are accepted only inside the cells where icons are drawn,
computed from the layout: the toolbar buttons' icons, the tree's icon columns and the scroll bar's two
arrow cells. One session serves both themes."""

import tempfile
from collections import Counter
from pathlib import Path

from lisp_demos import Machine
from create_screen import BODY, ESCAPE, Desk, bar_text, motion, tap
from create_frame import DIVIDER, STATUS_H, TOOLBAR_H, first
from create_code import BAR_W, VIEW_X, VIEW_Y, theme
from create_views import map_geometry, left_pane
from create import FILE, broken_image, launch, quit_studio
from create_output import VIEW, BUILD

ROOT = Path(__file__).resolve().parents[3]
THEMES = ROOT / "system" / "themes"
ATLAS = ROOT / "build" / "TOOLBAR.ICN"
ICON = 16
# The bar's row showing CREATE's menus, and where the File drop-down's card and its shadow can lie.
MENUS, CARD, FRAME_BAR = (0, 0, 336, 16), (0, 16, 512, 256), (0, 0, 1024, 16)


def theme_keys(name):
    return dict(line.split("=", 1) for line in (THEMES / (name + ".THM")).read_text().splitlines()
                if "=" in line and not line.startswith("#"))


def roles(name):
    """The 16 role indices of a theme file, from its role.NAME=INDEX keys."""
    keys = {k: v for k, v in theme_keys(name).items() if k.startswith("role.")}
    assert len(keys) == 16, keys
    return {int(v) for v in keys.values()}


def content_rects():
    """The rectangles whose pixels are the user's: the code view's text, right of its gutter and left
    of its ScrollBar, the map's cells and the palette's swatches."""
    x, y, w, h = BODY
    docs_x = x + first(w, 200) + DIVIDER
    docs_h = first(h - TOOLBAR_H - STATUS_H, 780)
    left_x, _, left_w, _ = left_pane()
    code_x = left_x + left_w + DIVIDER
    rects = [(code_x + 48, VIEW_Y, x + w - BAR_W - code_x - 48, docs_h - 22)]
    (ox, oy), cell, (px, py), cols = map_geometry(*left_pane())
    rects.append((ox, oy, 20 * cell, 15 * cell))
    rects.append((px, py, 30 * cols, 46 * ((16 + cols - 1) // cols)))
    return rects


def atlas_colours():
    """The palette indices that the toolbar icon atlas draws with, without its transparent 0."""
    data = ATLAS.read_bytes()
    count = int.from_bytes(data[:4], "little")
    assert len(data) == 4 + count * ICON * ICON, (len(data), count)
    return set(data[4:]) - {0}


GROUPS = (3, 5, 2, 1)  # the toolbar's buttons between its separators
BUTTON_W, BUTTON_H, SEPARATOR_W, MARGIN = 24, 22, 8, 2


def icon_cells():
    """The rectangles where an icon is drawn: the 16 pixel icon of each toolbar button, the tree's
    icon columns (an expander and the node's icon at each of three depths), and the scroll bar's
    arrow cells."""
    x, y, w, h = BODY
    cells, bx = [], x + MARGIN
    for g, count in enumerate(GROUPS):
        for _ in range(count):
            cells.append((bx + 4, y + MARGIN + 3, ICON, ICON))
            bx += BUTTON_W
        bx += SEPARATOR_W
    tree_w, docs_h = first(w, 200), first(h - TOOLBAR_H - STATUS_H, 780)
    cells.append((x, y + TOOLBAR_H, 4 * ICON, h - TOOLBAR_H - STATUS_H))
    bar_x = x + w - BAR_W
    cells.append((bar_x, VIEW_Y, ICON, ICON))
    cells.append((bar_x, y + TOOLBAR_H + docs_h - ICON, ICON, ICON))
    return cells


def inside(rects, px, py):
    return any(rx <= px < rx + rw and ry <= py < ry + rh for rx, ry, rw, rh in rects)


def stray(desk, allowed, region, content, icons=()):
    """The pixels of region (x, y, w, h) that are neither a role nor, inside a content rectangle or
    an icon cell, acceptable: a Counter of (index, x, y of its 16 pixel cell) to a count. Inside an
    icon cell the atlas's colours are acceptable too."""
    x, y, w, h = region
    colours = atlas_colours()
    bad = Counter()
    for j, row in enumerate(desk.region(x, y, w, h)):
        if set(row) <= allowed:
            continue
        for i, index in enumerate(row):
            px, py = x + i, y + j
            if index in allowed or inside(content, px, py):
                continue
            if index in colours and inside(icons, px, py):
                continue
            bad[(index, px // 16 * 16, py // 16 * 16)] += 1
    return bad


def card(desk, before):
    """The open drop-down's card: the box of pixels that changed since before (a region read at
    CARD), less the 8 pixel shadow to its right and below."""
    now = desk.region(*CARD)
    changed = [(i, j) for j, (a, b) in enumerate(zip(before, now)) for i, (p, q) in enumerate(zip(a, b)) if p != q]
    assert changed, "the drop-down did not open"
    x0, y0 = min(i for i, _ in changed), min(j for _, j in changed)
    x1, y1 = max(i for i, _ in changed) - 8, max(j for _, j in changed) - 8
    return CARD[0] + x0, CARD[1] + y0, x1 - x0 + 1, y1 - y0 + 1


def park_pointer(desk):
    desk.act(motion(1000, 750), ticks=8)


def arrange(desk):
    """The Output pane showing the failed build of /WORK/BROKEN, with the map beside the code."""
    launch(desk, "create BROKEN")
    desk.menu(VIEW, 3)
    desk.step(6)
    desk.menu(BUILD, 1)
    desk.wait(lambda: "CC" not in desk.tasks(), "the compiler to finish", ticks=60)
    desk.step(4)
    desk.menu(VIEW, 1)
    desk.step(6)
    desk.act(motion(1000, 750), ticks=8)


def report(name, what, bad):
    assert not bad, (name, what, bad.most_common(12))


def check(desk, name):
    theme(desk, name)
    park_pointer(desk)
    keys, allowed = theme_keys(name), roles(name)
    report(name, "window body", stray(desk, allowed, BODY, content_rects(), icon_cells()))
    # Row 0 and the card are drawn by the desktop, in the roles and the frame's bar colours. FRIENDLY
    # shows CREATE's menus there and a File drop-down; WORK keeps the frame bar, MAIN and DESKTOP.
    bar = allowed | {int(keys["bar"]), int(keys["bar_text"])}
    if name == "WORK":
        report(name, "frame bar", stray(desk, bar, FRAME_BAR, ()))
    else:
        assert bar_text(desk, 1, 6) == "Create", bar_text(desk, 1, 6)
        report(name, "global bar", stray(desk, bar, MENUS, ()))
        before = desk.region(*CARD)
        desk.click(8 * FILE + 4, 8)
        desk.step(2)
        park_pointer(desk)
        report(name, "File drop-down", stray(desk, bar, card(desk, before), ()))
        desk.act(*tap(ESCAPE), ticks=3)
    print("PASS frame_%s" % name.lower())


def main():
    with tempfile.TemporaryDirectory() as tmp, Machine("build/cons32-mcp", "build/kernel.c32n",
                                                       broken_image(Path(tmp)), "--graphics", "v2",
                                                       "--disk-volatile") as m:
        desk = Desk(m)
        desk.step(8)
        arrange(desk)
        for name in ("FRIENDLY", "WORK"):
            check(desk, name)
        theme(desk, "FRIENDLY")
        quit_studio(desk)
    print("Toolkit frame: CREATE draws its chrome with theme roles only in FRIENDLY and WORK")


if __name__ == "__main__":
    main()
