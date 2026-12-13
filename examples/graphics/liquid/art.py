# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Build LIQUID's indexed panorama, optical fields and scanline tables."""
from math import cos, exp, hypot, pi, sin, sqrt
from random import Random
from struct import pack
import sys

W, H, SEA, D = 640, 480, 300, 224
rng = Random(3202)
rgb = [0x070A20, 0x401766, 0xFF995F, 0x251954, 0x372560, 0x5E3478, 0x171539,
       0x0C1029, 0x101333, 0x492355, 0x804170, 0xDB527C, 0xFF7685, 0xFFDB93,
       0xFAF2CD, 0x44D4DE, 0x167995, 0x14466B, 0x0B254A, 0x0F1A37, 0xAAA3E6,
       0xF9FFFF, 0xBAFFFF, 0x79EAFD, 0x2FB5DE, 0x316FAD, 0x654890, 0xC379C8]
pixels = bytearray([1]) * (W * H)


def box(x, y, w, h, color):
    left, right = max(0, x), min(W, x + w)
    if left < right:
        for row in range(max(0, y), min(H, y + h)):
            pixels[row * W + left:row * W + right] = bytes([color]) * (right - left)


def skyline():
    for _ in range(245):
        x, y = rng.randrange(W), rng.randrange(194)
        box(x, y, 1, 1, rng.choice([5, 20, 14]))
        if rng.randrange(22) == 0:
            box(x - 2, y, 5, 1, 20)
            box(x, y - 3, 1, 7, 20)
            box(x, y, 1, 1, 21)
    for y in range(67, 258):
        half = int(sqrt(96**2 - (y - 162)**2))
        if y < 154 or (y - 154) % 12 >= (y - 146) // 15 + 1:
            box(445 - half, y, 2 * half, 1, 2)
    for _ in range(53):
        x, y = rng.randrange(W), rng.randrange(138, 241)
        box(x, y, rng.randrange(9, 72), rng.randrange(1, 4), rng.choice([10, 11, 12]))
    for layer in range(3):
        x = -8
        while x < W:
            w = rng.randrange(8, 20) + layer * 6
            y = 198 + 26 * layer + rng.randrange(-18, 32)
            y -= int(70 * exp(-((x - 163) / 95)**2))
            y -= int(48 * exp(-((x - 591) / 53)**2))
            tower(x, y, w, layer)
            x += w + rng.randrange(4)
    for x, y, w in [(99, 119, 23), (135, 84, 30), (212, 148, 25), (556, 138, 28)]:
        tower(x, y, w, 2)
        box(x + w // 2, y - 39, 1, 39, 7)
        box(x + w // 2, y - 40, 2, 2, 13)
        for j in range(3):
            box(x + j * 2, y + 5 * j, w - 4 * j, 2, 15 if x < 200 else 12)
    box(0, SEA - 8, W, 8, 7)
    for x in range(0, W, 8):
        box(x, SEA - 6, 4, 1, rng.choice([13, 15, 12]))


def tower(x, y, w, layer):
    c = [5, 3, 7][layer]
    box(x, y, w, SEA - y, c)
    box(x + w // 4, y - 5, w // 2, 5, c)
    box(x + w * 3 // 4, y, w // 4, SEA - y, [10, 9, 8][layer])
    if layer:
        neon = rng.choice([11, 12, 13, 15, 16])
        box(x + w - 2, y + 1, 1, rng.randrange(9, 45), neon)
        for j in range(y + 5, SEA - 2, 5):
            for i in range(x + 2, x + w - 3, 4):
                if rng.randrange(4) == 0:
                    box(i, j, 2, 2, rng.choice([neon, 10, 17]))


def water():
    for y in range(SEA, H):
        source = SEA - 1 - int((y - SEA) * 0.9)
        shift = rng.randrange(-7, 8)
        for x in range(W):
            c = pixels[source * W + (x + shift) % W]
            if c == 2:
                c = rng.choice([11, 12, 13, 2])
            elif c < 10 and rng.randrange(4):
                c = 1
            pixels[y * W + x] = c
        for _ in range(24):
            box(rng.randrange(W), y, rng.randrange(2, 32), 1, rng.choice([1, 1, 18, 19]))
        for _ in range(3):
            box(445 + rng.randrange(-71, 55), y, rng.randrange(3, 25), 1, rng.choice([11, 12, 13]))


def lens():
    u, v, mask = (bytearray(D * D) for _ in range(3))
    for i in range(D * D):
        x, y = (i % D - 111.5) / 112, (i // D - 111.5) / 112
        r = hypot(x, y)
        if r > 1:
            continue
        z = sqrt(1 - r * r)
        # A magnifying centre and a strongly curved outer meniscus.
        scale = 0.53 + 0.44 * r**5
        u[i], v[i] = round(111.5 + 112*x*scale), round(111.5 + 112*y*scale)
        light = max(0, -0.44*x - 0.72*y + 0.53*z)
        strength = (1 - z)**2 * (1.15 - 0.49*x - 0.39*y) + 1.1 * light**70
        if 0.88 < r < 0.93 and y > 0.45:
            strength += 0.52 * sin((r - 0.88) * pi / 0.05)
        if 0.78 < r < 0.83 and y < -0.5 and x < -0.08:
            strength += 0.86
        mask[i] = 1 if strength < 0.12 else 27 - min(6, int(strength * 6))
    return u + v + mask


def gradient(stops, y):
    for (lo, a), (hi, b) in zip(stops, stops[1:]):
        if lo <= y <= hi:
            return sum(round(((a >> s & 255) * (hi - y) + (b >> s & 255) * (y - lo))
                             / (hi - lo)) << s for s in (0, 8, 16))
    raise ValueError(y)


def tables():
    sky = [(0, 0x070C32), (79, 0x332078), (165, 0xBC4089), (235, 0xFF9160),
           (299, 0xFFBD78), (300, 0x531E56), (356, 0x172257), (479, 0x060E28)]
    sun = [(0, 0xFFFFDC), (85, 0xFFF6A6), (175, 0xFF9B51), (260, 0xFC416F), (479, 0xFF9762)]
    for y in range(H):
        for index, stops in [(1, sky), (2, sun)]:
            yield 0x80000000 | ((0x100 + index) << 10) | y
            yield gradient(stops, y)


def ripples():
    for frame in range(32):
        phase = frame * pi / 16
        for y in range(H):
            swell = sin(y * 0.19 + phase) + 0.5 * cos(y * 0.75 - phase * 2)
            yield round(swell * (y - SEA + 24) / 18) % W if y >= SEA else 0


def words(values):
    return b''.join(pack('<I', v & 0xffffffff) for v in values)


skyline()
water()
with open(sys.argv[1], 'wb') as out:
    out.write(words(rgb + [0] * (256 - len(rgb))))
    out.write(words(tables()))
    out.write(words(round(1024 * sin(n * pi / 256)) for n in range(512)))
    out.write(pixels + lens() + words(ripples()))

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
