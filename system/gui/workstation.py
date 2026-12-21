# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Build the guest's indexed workstation atlas. Zero is the blitter key."""

from itertools import groupby

WIDTH, HEIGHT = 1024, 80
pixels = bytearray(WIDTH * HEIGHT)
# Ink, silver, violet, sea glass, amber, lacquer, blue and lime.
palette = """
101427 282f48 4b556e 76859b aebbc9 d1dae4 eff6ff ffffff
363568 535289 7073b7 9097d7 b3bcf5 d7dbff 246579 42b6be
8df5ed 865429 c68a37 fac354 ffe9a1 a33555 ed6080 ffa4a1
284889 387ace 66acf7 b7e4ff 347859 6bcb79 c5fc81 141a33
""".split()


def dot(x, y, color):
    pixels[y * WIDTH + x] = color + 64


def box(x, y, w, h, color):
    for row in range(y, y + h):
        i = row * WIDTH + x
        pixels[i:i + w] = bytes([64 + color]) * w


def bevel(x, y, w, h, face, light=6, shadow=2):
    box(x, y, w, h, shadow)
    box(x, y, w - 1, h - 1, light)
    box(x + 1, y + 1, w - 2, h - 2, face)


def disc(cx, cy, r, color):
    for dy in range(-r, r + 1):
        dx = int((r * r - dy * dy) ** .5)
        box(cx - dx, cy + dy, 2 * dx + 1, 1, color)


def glass(x, y, base, face, shine):
    box(x, y, 12, 6, base)
    box(x + 1, y, 10, 4, face)
    box(x + 1, y, 10, 2, shine)
    box(x + 2, y, 3, 1, 7)


def titles():
    for y, fill, light, dark in [(0, 11, 13, 8), (16, 4, 6, 2)]:
        bevel(0, y, WIDTH, 16, fill, light, dark)
        bevel(0, y, 24, 16, fill, light, dark)
        # An inset glass indicator catches the light on the focused title.
        bevel(5, y + 4, 14, 8, 3, 1, light)
        lens = (14, 15, 16) if not y else (3, 4, 5)
        glass(6, y + 5, *lens)
        if not y:
            box(24, y + 1, WIDTH - 120, 1, 12)
            box(24, y + 14, WIDTH - 120, 1, 10)
        for i in range(4):
            x = WIDTH - 96 + i * 24
            bevel(x, y, 24, 16, fill, light, dark)
            if i == 0:
                for j in range(3):
                    box(x + 6 + j * 4, y + 3, 2, 10 - j * 3, dark)
                    box(x + 6, y + 11 - j * 3, 4 * j + 2, 2, dark)
            elif i == 1:
                bevel(x + 8, y + 6, 7, 6, 5, 7, 1)
            elif i == 2:
                bevel(x + 5, y + 3, 14, 10, 5, 7, 1)
                box(x + 6, y + 5, 12, 2, dark)
            else:
                for j in range(8):
                    box(x + 7 + j, y + 4 + j, 2, 1, 1)
                    box(x + 14 - j, y + 4 + j, 2, 1, 1)


def terminal():
    box(11, 39, 41, 6, 31)
    bevel(18, 32, 20, 8, 3)
    bevel(7, 4, 41, 32, 4)
    bevel(10, 7, 35, 24, 0, 2, 6)
    for j in range(7):
        box(14 + min(j, 6 - j), 12 + j, 2, 1, 30)
    box(21, 18, 8, 2, 29)
    box(39, 32, 4, 2, 30)
    bevel(7, 38, 39, 6, 5)
    for x in range(11, 44, 3):
        box(x, 39, 1, 3, 3)


def folder(x):
    box(x + 9, 38, 44, 6, 31)
    bevel(x + 5, 8, 19, 10, 19, 20, 17)
    bevel(x + 5, 12, 40, 29, 18, 20, 17)
    for i in range(3):
        bevel(x + 10 + 2 * i, 8 + 3 * i, 32, 23, 6 - i, 7, 2)
    for i in range(21):
        left = x + 12 - i // 3
        box(left, 21 + i, 41, 1, 19 if i else 20)
        dot(left, 21 + i, 20)
        dot(left + 40, 21 + i, 17)
    box(x + 19, 26, 19, 4, 20)
    box(x + 6, 42, 40, 1, 17)


def paint(x):
    disc(x + 27, 26, 19, 31)
    disc(x + 24, 23, 19, 17)
    disc(x + 24, 21, 18, 20)
    disc(x + 21, 29, 5, 17)
    disc(x + 21, 30, 4, 1)
    for dx, dy, color in [(12, 20, 22), (18, 11, 19), (28, 10, 29), (35, 17, 25)]:
        disc(x + dx, dy, 4, color - 1)
        disc(x + dx, dy - 1, 3, color)
        box(x + dx - 1, dy - 3, 2, 1, 7)
    for i in range(27):
        box(x + 50 - i, 12 + i, 4, 2, 17 if i < 17 else 2)
        box(x + 50 - i, 12 + i, 2, 1, 19 if i < 17 else 6)
    disc(x + 25, 39, 5, 21)
    box(x + 19, 41, 7, 2, 22)


def music(x):
    for i in range(5):
        box(x + 4, 15 + i * 5, 48, 1, 3)
    for dx, dy in [(16, 37), (36, 31)]:
        disc(x + dx + 2, dy + 2, 7, 31)
        disc(x + dx, dy, 6, 14)
        disc(x + dx, dy - 1, 5, 15)
        box(x + dx - 2, dy - 4, 4, 2, 16)
        bevel(x + dx + 3, dy - 26, 4, 26, 15, 16, 14)
    for i in range(24):
        box(x + 19 + i, 11 - i // 4, 1, 7, 15)
        dot(x + 19 + i, 11 - i // 4, 16)


def cube(x, y, top, left, right):
    for i in range(20):
        h = min(i, 19 - i) // 2
        box(x + i, y + 5 - h, 1, 10, left if i < 10 else right)
        box(x + i, y + 5 + h, 1, 10, left if i < 10 else right)
        box(x + i, y + 5 - h, 1, 2 * h + 1, top)


def listener(x):
    disc(x + 29, 26, 20, 31)
    disc(x + 27, 23, 20, 8)
    for i in range(18):
        disc(x + 27 - i // 4, 23 - i // 3, 18 - i, 9 + i // 4)
    for i in range(24):
        box(x + 19 + i // 2, 11 + i, 5, 1, 1)
        if i > 10:
            box(x + 31 - i // 2, 11 + i, 4, 1, 1)


def turtle(x):
    """Logo's turtle from above: legs, head and tail round a green shell of plates."""
    disc(x + 30, 28, 17, 31)
    for dx, dy in [(13, 15), (41, 15), (13, 37), (41, 37)]:
        disc(x + dx, dy, 5, 28)
        disc(x + dx, dy - 1, 3, 29)
    box(x + 26, 41, 3, 4, 28)
    disc(x + 27, 8, 6, 28)
    disc(x + 27, 7, 5, 29)
    dot(x + 25, 5, 0)
    dot(x + 29, 5, 0)
    disc(x + 27, 26, 16, 28)
    disc(x + 27, 25, 14, 29)
    disc(x + 27, 24, 7, 30)
    for dx, dy in [(19, 17), (35, 17), (19, 32), (35, 32)]:
        disc(x + dx, dy, 3, 30)
    box(x + 24, 19, 3, 1, 7)


def arrow(x):
    for i in range(16):
        w = min(i + 1, 13) if i < 13 else 16 - i
        box(x, 32 + i, w, 1, 0)
        if i < 12 and w > 2:
            box(x + 1, 32 + i, w - 2, 1, 7)
    for i in range(8):
        box(x + 4 + i // 2, 43 + i, 5, 1, 0)
        if i < 7:
            box(x + 5 + i // 2, 43 + i, 3, 1, 7)


# The atlas rows below the title strips, as (left, right) columns, one entry per picture. The icons'
# eight 56-pixel slots, the task buttons, the emblem and the pointers must not overlap: an arrow once
# sat inside the Logo slot, and each was drawn with the other's pixels.
ICONS_END = 8 * 56
ARROW_X = 984
BADGES_X = 888


def check_layout():
    pictures = [(0, ICONS_END), (448, 856), (864, 880), (BADGES_X, BADGES_X + 6 * 16), (ARROW_X, ARROW_X + 16)]
    pictures.sort()
    for (_, right), (left, _) in zip(pictures, pictures[1:]):
        assert right <= left, ("atlas pictures overlap", pictures)
    assert pictures[-1][1] <= WIDTH, ("atlas picture past the edge", pictures)


def pointers():
    # Keep the tip and 16 x 19 damage rectangle identical for every action.
    print(f"#define POINTER_ARROW {ARROW_X}")
    arrow(ARROW_X)
    badges = [
        ("MOVE", 16, (8, 28, 42, 127, 42, 28, 8)),
        ("SIZE", 16, (112, 96, 80, 8, 5, 3, 7)),
        ("MIN", 20, (0, 0, 0, 0, 62, 62, 0)),
        ("ZOOM", 27, (0, 127, 127, 65, 65, 127, 0)),
        ("RESTORE", 27, (31, 17, 125, 69, 71, 68, 124)),
        ("CLOSE", 23, (0, 99, 54, 28, 54, 99, 0)),
    ]
    for i, (action, face, rows) in enumerate(badges):
        x = BADGES_X + i * 16
        print(f"#define POINTER_{action} {x}")
        arrow(x)
        bevel(x + 5, 40, 11, 11, face, 0, 0)
        box(x + 6, 41, 9, 1, 7)
        for y, bits in enumerate(rows):
            for dx in range(7):
                if bits & (64 >> dx):
                    dot(x + 7 + dx, 42 + y, 0)


check_layout()
titles()
# Use local icon coordinates below the two title strips.
atlas, pixels = pixels, pixels[32 * WIDTH:]
terminal()
folder(56)
paint(112)
music(168)
cube(230, 22, 20, 19, 18)
cube(251, 22, 27, 26, 25)
cube(240, 6, 23, 22, 21)
listener(280)
bevel(349, 4, 30, 39, 6)
for y in range(12, 38, 5):
    box(354, y, 19, 2, 3)
turtle(392)
atlas[32 * WIDTH:] = pixels
pixels = atlas
pointers()
# Raised and pressed buttons for the workspace and running tasks.
for y, face, light, dark in [(32, 5, 7, 2), (48, 11, 8, 13), (64, 3, 5, 1)]:
    bevel(448, y, 256, 16, face, light, dark)
    bevel(712, y, 144, 16, face, light, dark)
    bevel(718, y + 3, 14, 10, 6, 7, 2)
    box(719, y + 4, 12, 2, 9)
    # Match the title light on active tasks. Amber marks a hidden window.
    if y == 48:
        glass(719, y + 6, 14, 15, 16)
    elif y == 64:
        glass(719, y + 6, 17, 19, 20)
# Three joined faces of a small workstation emblem.
for i in range(16):
    dy = min(i, 15 - i) // 2
    box(864 + i, 36 + dy, 1, 8, 14 if i < 8 else 9)
    box(864 + i, 36 - dy, 1, 2 * dy + 1, 16)
print("static U32 art_colours[] = {")
for i in range(0, len(palette), 8):
    print("    " + ", ".join("0x" + c for c in palette[i:i + 8]) + ",")
print("};")
# A run is a 24-bit length followed by its palette byte.
runs = [(len(list(group)) << 8) | color for color, group in groupby(pixels)]
print("static U32 art_runs[] = {")
for i in range(0, len(runs), 10):
    print("    " + ", ".join(str(r) for r in runs[i:i + 10]) + ",")
print("};")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
