# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Bake the visible surface normals of a trefoil. The guest supplies the light."""

from math import atan2, cos, sin, sqrt, tau
from pathlib import Path
import sys


def knot():
    # Sweep a sphere along the curve. Keep subpixel centres until the nearest
    # visible point is known so rounding does not introduce ridges in the tube.
    depth = [-1000.0] * (640 * 480)
    visible = [None] * len(depth)
    radius = 37
    for i in range(2400):
        t = tau * i / 2400
        cx = 320 + 85 * (sin(t) + 2 * sin(2 * t))
        cy = 276 + 76 * (cos(t) - 2 * cos(2 * t))
        cz = 70 * sin(3 * t)
        for y in range(round(cy) - radius, round(cy) + radius + 1):
            dy = y - cy
            width2 = radius * radius - dy * dy
            if width2 <= 0:
                continue
            half = sqrt(width2)
            for x in range(int(cx - half) + 1, int(cx + half) + 1):
                dx = x - cx
                dz = sqrt(max(0, width2 - dx * dx))
                index = y * 640 + x
                if cz + dz > depth[index]:
                    depth[index] = cz + dz
                    visible[index] = (dx, dy, dz)
    return bytes(encode(n) if n else 0 for n in visible)


def encode(normal):
    # Match materials() in main.c. All sectors at the pole share entry 1.
    x, y, z = normal
    sector = round(32 * atan2(y, x) / tau) % 32
    ring = round(28 * atan2(sqrt(x * x + y * y), z) / tau)
    return 1 if ring == 0 else ring * 32 + sector


Path(sys.argv[1]).write_bytes(knot())

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
