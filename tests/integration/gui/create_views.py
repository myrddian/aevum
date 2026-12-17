# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""CREATE's map, sprite, tile and music views in a studio window at BODY with the tree and the Output
pane shown: painting the map in a split beside the code, and imports through the file dialog from the
Project menu and from a view's Import... button."""

from create_screen import BODY, ENTER, chars, motion, tap
from create_frame import DIVIDER, first
from create_code import VIEW_X, VIEW_Y

DOWN, UP = 0x03010001, 0x03000001
RIGHT_DOWN, RIGHT_UP = 0x03010003, 0x03000003
VIEW, PROJECT = 18, 23
# Tiles 0 and 1 after the import of T.TIL: the floor's colour 1 and the imported 12. Sprite S.SPR is 11.
FLOOR, WALL, HERO = 1, 12, 11
# The cells of the gems other than the one next to the hero's start.
GEMS = ((17, 3), (2, 6), (15, 10), (1, 13))
# A view's Import... and Clear buttons, and where its content starts.
IMPORT, CLEAR, CONTENT = (8, 8), (112, 8), 40
FRAME, FRAME_PITCH, TILE, TILE_PITCH, TILE_ROW = 64, 72, 36, 40, 56


def map_geometry(x, y, w, h):
    """A MapView over (x, y, w, h): the map 8 pixels in from the top left, cells of 8 times a scale
    from 1 to 3 that fits the width and the height that the palette leaves, then the palette 8 pixels
    under the map, 30 pixel swatches in as many columns as fit, at most 16, in rows 46 pixels apart.
    Returns the map's origin, the cell size, and the palette's origin and columns."""
    cols = max(1, min(16, (w - 16) // 30))
    rows = (16 + cols - 1) // cols
    scale = max(1, min(3, (w - 16) // 160, (h - 24 - 46 * rows) // 120))
    return (x + 8, y + 8), 8 * scale, (x + 8, y + 16 + 120 * scale), cols


def left_pane():
    """The first Tabs' view in a split: the documents' area halved."""
    x, y, w, h = BODY
    docs_x = x + first(w, 200) + DIVIDER
    docs_h = first(h - 44, 780)
    return docs_x, VIEW_Y, first(x + w - docs_x, 500), docs_h - 22


class Map:
    def __init__(self, desk):
        self.desk = desk
        self.origin, self.cell, self.palette, self.cols = map_geometry(*left_pane())

    def at(self, cx, cy):
        return self.origin[0] + cx * self.cell + self.cell // 2, self.origin[1] + cy * self.cell + self.cell // 2

    def colour(self, cx, cy):
        """A cell's colour near its top left, away from the pointer that a click leaves on its centre."""
        return self.desk.pixel(self.origin[0] + cx * self.cell + 2, self.origin[1] + cy * self.cell + 2)

    def click(self, cx, cy):
        self.desk.click(*self.at(cx, cy))

    def shows(self, what, *cells):
        """Waits for each cell to show its colour."""
        until(self.desk, what, lambda: all(self.colour(*cell) == colour for cell, colour in cells))

    def swatch(self, i):
        x, y = self.palette
        self.desk.click(x + 30 * (i % self.cols) + 14, y + 46 * (i // self.cols) + 14)

    def stroke(self, start, end, down=DOWN, up=UP):
        """A press on start, motion to end in cells and a release there."""
        self.desk.act(motion(*self.at(*start)), down)
        for cx in range(start[0] + 1, end[0] + 1):
            self.desk.act(motion(*self.at(cx, start[1])))
        self.desk.act(up)


def map_paint(desk, lang):
    """View > Split puts the code beside the map, which then paints: swatch 1 and a drag along row 2
    paint the wall, Z undoes the stroke, a right drag along row 3 erases to the floor and Z brings
    the walls back, a click paints cell (2, 2), and swatch 0 and key 1 change the brush. In HolyC32
    key 0 erases the gems but the one next to the hero's start, so that taking it wins."""
    desk.menu(VIEW, 1)
    m = Map(desk)
    m.shows("the split", ((4, 2), FLOOR), ((4, 3), WALL))
    m.swatch(1)
    m.stroke((2, 2), (6, 2))
    m.shows("the drag to paint row 2", ((2, 2), WALL), ((4, 2), WALL), ((6, 2), WALL))
    desk.act(*chars("z"))
    m.shows("Z to undo the stroke", ((4, 2), FLOOR))
    m.stroke((3, 3), (5, 3), RIGHT_DOWN, RIGHT_UP)
    m.shows("the right drag to erase row 3", ((3, 3), FLOOR), ((5, 3), FLOOR))
    desk.act(*chars("z"))
    m.shows("Z to restore row 3", ((4, 3), WALL))
    m.click(2, 2)
    m.swatch(0)
    m.click(10, 2)
    m.shows("swatch 0 to take the floor", ((2, 2), WALL), ((10, 2), FLOOR))
    desk.act(*chars("1"))
    m.click(10, 2)
    m.shows("key 1 to take the wall", ((10, 2), WALL))
    if lang == "hc":
        desk.act(*chars("0"))
        for cell in GEMS:
            m.click(*cell)
        m.shows("the gems to go", *((cell, FLOOR) for cell in GEMS))


def tree_open(desk, label):
    """Selects the part labelled in the project tree and opens it with Enter."""
    x, y = BODY[0], BODY[1] + 28
    found = desk.find(label, x, y, 120, 16 * 11)
    assert found, "no %s in the tree" % label
    desk.click(found[0] + 4, found[1] + 8, ticks=2)
    desk.act(*tap(ENTER), ticks=3)


def press(desk, where, dx=0):
    desk.click(VIEW_X + where[0] + 8 + dx, VIEW_Y + where[1] + 8, ticks=3)


def until(desk, what, predicate):
    """Waits for the studio, which redraws the whole window after an event in a few frames."""
    desk.wait(predicate, what, ticks=20)


def type_path(desk, text):
    """Types text five characters a frame, which the studio's event queue holds."""
    for i in range(0, len(text), 5):
        desk.act(*chars(text[i:i + 5]), ticks=2)


def choose(desk, path):
    """Types the rest of path after the dialog's /WORK and takes it with Enter."""
    type_path(desk, path[5:])
    desk.act(*tap(ENTER), ticks=3)


def dialog_list(desk):
    """The top left of the file dialog's list: the dialog centred in the window, its 320 by 188
    content under a 22 pixel title and an 8 pixel margin, and the list under the 24 pixel field."""
    x, y, w, h = BODY
    return x + (w - 336) // 2 + 8, y + (h - 258) // 2 + 22 + 8 + 28


def import_sprite_dialog(desk):
    """Sprites 0 shows the starter's hero. Project > Import Sprite opens the file dialog on /WORK,
    where a click on PIXEL.SPR and Enter import it into bank 0, which Sprites 0 then shows."""
    tree_open(desk, "Sprites 0")
    centre = (VIEW_X + 8 + FRAME // 2, VIEW_Y + CONTENT + 24 + FRAME // 2)
    until(desk, "a description of bank 0", lambda: desk.find("8 x 8, 2 frames", VIEW_X + 8, VIEW_Y + CONTENT, 1, 1))
    assert desk.pixel(*centre) != HERO, desk.pixel(*centre)
    desk.menu(PROJECT, 1)
    x, y = dialog_list(desk)
    until(desk, "PIXEL.SPR in the file dialog", lambda: desk.find("PIXEL.SPR", x, y, 48, 16 * 6))
    entry = desk.find("PIXEL.SPR", x, y, 48, 16 * 6)
    desk.click(entry[0] + 8, entry[1] + 8, ticks=2)
    desk.act(*tap(ENTER), ticks=3)
    until(desk, "Sprites 0 to show PIXEL.SPR", lambda: desk.pixel(*centre) == HERO)
    assert desk.find("8 x 8, 1 frame", VIEW_X + 8, VIEW_Y + CONTENT, 1, 1), "no new description"


def tile_at(i):
    return VIEW_X + 8 + TILE_PITCH * i, VIEW_Y + CONTENT + 24


def import_tiles(desk):
    """In Tiles a click selects tile F, and Import... fills it with T.TIL. Tile 1, selected again,
    takes T.TIL from Project > Import Tiles."""
    tree_open(desk, "Tiles")
    x, y = tile_at(15)
    desk.click(x + 18, y + 18, ticks=2)
    until(desk, "tile F selected", lambda: desk.find("Imports start at tile F", VIEW_X + 8, VIEW_Y + CONTENT, 1, 1))
    press(desk, IMPORT)
    choose(desk, "/WORK/T.TIL")
    until(desk, "tile F to show T.TIL", lambda: desk.pixel(x + 4, y + 4) == WALL)
    x, y = tile_at(1)
    desk.click(x + 18, y + 18, ticks=2)
    desk.menu(PROJECT, 2)
    choose(desk, "/WORK/T.TIL")
    until(desk, "tile 1 to show T.TIL", lambda: desk.pixel(x + 4, y + 4) == WALL)


def music_says(desk, text):
    return desk.find(text, VIEW_X + 8, VIEW_Y + CONTENT, 1, 1)


def import_music(desk):
    """Music shows No score, then the score that its Import... takes from M.MUS."""
    tree_open(desk, "Music")
    until(desk, "Music to say No score", lambda: music_says(desk, "No score"))
    press(desk, IMPORT)
    choose(desk, "/WORK/M.MUS")
    until(desk, "Music to describe M.MUS", lambda: music_says(desk, "Score: 120 BPM, 1 bar"))


def clear_music(desk):
    """Clear removes the score, and Project > Import Music brings it back for the game."""
    press(desk, CLEAR)
    until(desk, "Clear to remove the score", lambda: music_says(desk, "No score"))
    desk.menu(PROJECT, 3)
    choose(desk, "/WORK/M.MUS")
    until(desk, "Import Music to take M.MUS", lambda: music_says(desk, "Score: 120 BPM, 1 bar"))


def art_views(desk):
    import_sprite_dialog(desk)
    print("PASS import_sprite_dialog")
    import_tiles(desk)
    print("PASS import_tiles")
    import_music(desk)
    print("PASS import_music")
    clear_music(desk)
    print("PASS clear_music")
    tree_open(desk, "GAME.C")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
