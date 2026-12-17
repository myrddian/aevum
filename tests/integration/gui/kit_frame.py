# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""A toolkit window draws its chrome with the theme's 16 roles and nothing else. CREATE, with the map
beside the code and the Output pane showing a build error, is read back from the displayed raster
(palette indices) under FRIENDLY and WORK, and every pixel outside the content rectangles, the code
view's text and the map's cells and swatches, must be one of the roles in system/themes/NAME.THM.
The exception is the toolbar icon atlas, whose bitmaps keep their workstation colours in every theme
(spec/abi/libgui-v1.md): a pixel of the atlas's colours that is not a role is accepted only in a
cluster no larger than one 16 by 16 icon, such as a toolbar button, a tree row or a scroll arrow."""

import sys
import tempfile
from collections import Counter
from pathlib import Path

from lisp_demos import Machine
from create_screen import BODY, Desk, motion
from create_frame import DIVIDER, STATUS_H, TOOLBAR_H, first
from create_code import BAR_W, VIEW_X, VIEW_Y, theme
from create_views import map_geometry, left_pane
from create import broken_image, launch, quit_studio
from create_output import VIEW, BUILD

ROOT = Path(__file__).resolve().parents[3]
THEMES = ROOT / "system" / "themes"
ATLAS = ROOT / "build" / "TOOLBAR.ICN"
ICON = 16


def roles(name):
    """The 16 role indices of a theme file, from its role.NAME=INDEX keys."""
    keys = dict(line.split("=", 1) for line in (THEMES / (name + ".THM")).read_text().splitlines()
                if line.startswith("role."))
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


def clusters(points):
    """The bounding boxes (x0, y0, x1, y1) of the points, joined when within 2 pixels of each other."""
    left, boxes = set(points), []
    while left:
        todo = [left.pop()]
        box = [todo[0][0], todo[0][1], todo[0][0], todo[0][1]]
        while todo:
            x, y = todo.pop()
            for nx in range(x - 2, x + 3):
                for ny in range(y - 2, y + 3):
                    if (nx, ny) in left:
                        left.discard((nx, ny))
                        todo.append((nx, ny))
                        box = [min(box[0], nx), min(box[1], ny), max(box[2], nx), max(box[3], ny)]
            box = [min(box[0], x), min(box[1], y), max(box[2], x), max(box[3], y)]
        boxes.append(box)
    return boxes


def stray(desk, allowed):
    """The pixels of the window body outside the content rectangles that are not theme roles, as a
    Counter of (index, x, y of its 16 pixel cell) to a count. Pixels in the icon atlas's colours that
    sit in icon-sized clusters are not counted."""
    x, y, w, h = BODY
    rows = desk.region(x, y, w, h)
    rects = content_rects()
    icons, bad, points = atlas_colours(), Counter(), []
    for j, row in enumerate(rows):
        for i, index in enumerate(row):
            if index in allowed:
                continue
            px, py = x + i, y + j
            if any(rx <= px < rx + rw and ry <= py < ry + rh for rx, ry, rw, rh in rects):
                continue
            if index in icons:
                points.append((px, py))
            else:
                bad[(index, px // 16 * 16, py // 16 * 16)] += 1
    for x0, y0, x1, y1 in clusters(points):
        if x1 - x0 >= ICON or y1 - y0 >= ICON:
            bad[("cluster", x0, y0, x1, y1)] += 1
    return bad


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
    desk.act(motion(BODY[2] - 4, 750), ticks=8)


def check(desk, name):
    theme(desk, name)
    desk.act(motion(BODY[2] - 4, 750), ticks=8)
    bad = stray(desk, roles(name))
    assert not bad, (name, bad.most_common(12))
    print("PASS frame_%s" % name.lower())


def main(shot=None):
    with tempfile.TemporaryDirectory() as tmp, Machine("build/cons32-mcp", "build/kernel.c32n",
                                                       broken_image(Path(tmp)), "--graphics", "v2",
                                                       "--disk-volatile") as m:
        desk = Desk(m)
        desk.step(8)
        arrange(desk)
        if shot:
            shot(desk)
        for name in ("FRIENDLY", "WORK"):
            check(desk, name)
        theme(desk, "FRIENDLY")
        quit_studio(desk)
    print("Toolkit frame: CREATE draws its chrome with theme roles only in FRIENDLY and WORK")


if __name__ == "__main__":
    main()
