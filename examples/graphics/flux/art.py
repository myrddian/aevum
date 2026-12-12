# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Build Flux's shared 4 bpp atlas, sine table, fog banks and polar maps."""

from math import atan2, hypot, log, sin, tau
from pathlib import Path
from random import Random
import struct
import sys


INK = [
    0x06061A, 0x100F30, 0x20194E, 0x373077, 0x5850AD, 0xA59BF6,
    0x084775, 0x008FBC, 0x16E9EB, 0xBDFFFF, 0x741C70, 0xD62C8B,
    0xFF5884, 0xFF9B56, 0xFFE172, 0xFFF5D0,
]


def circuit(x, y):
    """One mirrored quadrant of the housing. Traces meet at the tile seams."""
    u, v = min(x, 255 - x), min(y, 255 - y)
    edge = min(u, v)
    a, b = sorted((u, v))
    if edge < 8:
        if edge in (2, 3, 4):
            return (6, 8, 6)[edge - 2] if (b + 8) % 32 > 3 else 0
        return [1, 0, 0, 0, 0, 0, 2, 3][edge]
    if a + b < 73:
        d = max(a, (a + b) * 0.707)
        if 18 <= d < 32:
            return (10, 11, 12, 13, 14, 15, 13)[int(d - 18) // 2]
        if 34 < d < 37 or 45 < d < 47:
            return 11
        return 2 if a + b < 70 else 4
    if a < 27:
        if 82 <= b < 119 and 12 <= a <= 20:
            return [6, 7, 8, 9, 9, 8, 7, 6, 1][a - 12] if b % 10 > 1 else 0
        if 22 <= a <= 24:
            return 3 if a == 22 else 0
        return 2
    if a + b < 88:
        return 0 if a + b < 83 else 3
    if b - a < 8 and a < 65:
        return [8, 8, 7, 6, 1, 1, 3, 4][b - a]
    trace = min(a - 28, a + b - 91)
    if 0 <= trace <= 9:
        return [4, 3, 2, 2, 1, 0, 6, 7, 6, 0][trace]
    return 1


def planet(x, y, ink):
    """A striped sunset behind the near half of a tilted orbital ring."""
    radius = hypot(x, y)
    u, v = x * .95 - y * .31, y * .95 + x * .31
    orbit = hypot(u, v * 4.3)
    if 56 <= orbit < 81 and (v >= 0 or radius > 49):
        return [0, 6, 7, 8, 9, 9, 8, 7, 0, 8, 6, 0, 8][int(orbit - 56) // 2]
    if radius <= 47:
        if y > -2 and (y + 2) % 9 <= (y + 2) // 10:
            return 1
        if radius > 44 and x - y > 12:
            return 15
        return [14, 14, 13, 13, 12, 12, 11, 11, 10, 10][int(y + 47) // 10]
    if 67 <= radius < 78:
        angle = atan2(y, x) / tau
        if angle * 8 % 1 < .10:
            return 1
        if radius < 69 or radius >= 76:
            return 4
        return (10, 11, 12, 11, 10)[int(radius - 69) * 5 // 7] if angle * 80 % 1 < .7 else 2
    if 81 <= radius < 87:
        return [3, 4, 3, 2, 1, 0][int(radius - 81)]
    return ink


def texture():
    rng = Random(32)
    pixels = [circuit(x, y) for y in range(256) for x in range(256)]
    for _ in range(118):
        x, y = rng.randrange(44, 212), rng.randrange(44, 212)
        if pixels[y * 256 + x] == 1:
            pixels[y * 256 + x] = rng.choice([3, 4, 5, 9])
    for x, y in [(80, 89), (155, 74), (98, 181), (177, 163)]:
        for step in (1, 256):
            for i, c in enumerate([4, 5, 9, 9, 9, 5, 4]):
                pixels[y * 256 + x + (i - 3) * step] = c
    for i, colour in enumerate(pixels):
        pixels[i] = planet(i % 256 - 127.5, i // 256 - 127.5, colour)
    return bytes(a + 16 * b for a, b in zip(pixels[::2], pixels[1::2]))


def hull(x, y):
    """Eight sections of a cylindrical wall, with alternating rows of lamps."""
    panel, u = divmod(x, 32)
    row, v = divmod(y, 64)
    d = min(u, 31 - u)
    rim = min(v, 63 - v)
    cyan = (panel + row) % 3 != 0
    light = [6, 7, 8, 9, 8, 7, 6] if cyan else [10, 11, 12, 15, 12, 11, 10]
    if rim < 10:
        if rim < 2:
            return 1
        if rim == 2 or rim == 9:
            return 4
        if rim == 5 and d > 1:
            return 8 if row % 2 else 12
        return 2 if d > 0 else 0
    if d < 2:
        return 0 if d == 0 else 3
    if 2 <= d <= 8 and 14 <= v <= 49:
        if 39 <= v <= 41 or 21 <= v <= 23:
            return 1
        return light[d - 2]
    if d >= 10:
        if 16 <= v < 27:
            return 3 if v % 3 == 0 else 1
        if 31 <= v <= 53 and (v + 2 * d) % 12 < 4:
            return 13 if (panel + row) % 4 == 1 else 4
        return 2
    return 3 if rim == 11 else 1


def tunnel():
    return bytes(hull(x, y) + 16 * hull(x + 1, y) for y in range(256) for x in range(0, 256, 2))


def fog(bank, rgb):
    brightness = min(1, (15 - bank) / 12) ** 1.4
    value = 0
    for n in (0, 8, 16):
        dark = (INK[0] >> n) & 255
        channel = (rgb >> n) & 255
        value |= round(dark + (channel - dark) * brightness) << n
    return value


def polar():
    """Depth increases towards the vanishing point. Twist the angle with depth."""
    angles, depths = bytearray(), bytearray()
    for row in range(352):
        for col in range(640):
            x, y = col - 319.5, row - 175.5
            depth = min(255, round(94 * log(366 / hypot(x, y))))
            angles.append(round(256 * atan2(y, x) / tau + .10 * depth) % 256)
            depths.append(depth)
    return angles + depths


def build():
    palette = [fog(b, rgb) for b in range(16) for rgb in INK]
    sine = [round(32768 * sin(tau * i / 1024)) for i in range(1024)]
    tables = struct.pack("<256I1024i", *palette, *sine)
    Path(sys.argv[1]).write_bytes(tables + texture() + tunnel() + polar())


if __name__ == "__main__":
    build()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
