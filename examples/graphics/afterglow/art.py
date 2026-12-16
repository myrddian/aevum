# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Static indexed artwork and coordinate fields for the guest pixel programs."""
from math import atan2, exp, hypot, log, pi, sin, cos, sqrt, tau
from random import Random
from struct import pack
import sys

rng = Random(3271)
colors = [0x02030c, 0x171842, 0xff9962, 0x05071c, 0x090e2b, 0x111843, 0x191d56,
          0x362560, 0x693975, 0x994179, 0xec5281, 0xfa755f, 0xffc177, 0xffefbc,
          0x1d576d, 0x38cbdf, 0x66ffff, 0xe7ffff, 0x211943, 0x9f9ad3, 0x695291,
          0x304a8c, 0x0f2f5b, 0x291439, 0x9054ae, 0xdc74ef, 0x69dbff, 0xfffaff,
          0xffc4e5, 0xc57ee0, 0x8961c6, 0x54327a]


def ramp(n, *stops):
    for i in range(n):
        a, r = divmod(i * (len(stops)-1), n)
        yield sum(round(((stops[a] >> s & 255)*(n-r) + (stops[a+1] >> s & 255)*r)/n) << s
                  for s in (0, 8, 16))


colors.extend(ramp(64, 0x04051d, 0x111049, 0x37278b, 0x115da7, 0x17e6e0, 0xfbfff4,
                   0xff676b, 0x7c2051, 0x04051d))
colors.extend(ramp(64, 0x0d1030, 0x402083, 0x9d269e, 0xff6663, 0xffdd91, 0xfffcce,
                   0x37dfca, 0x266199, 0x0d1030))
colors.extend(ramp(32, 0x150833, 0x8141af, 0xefabff, 0xffffff, 0x142357, 0x157aa7,
                   0x81ffee, 0xffffff, 0x150833))
for tint in [0x3c419d, 0x136da4, 0x188886, 0xbc457e]:
    colors.extend(ramp(16, 0x050419, tint, 0x63e6fa, 0xffffed))

# Original 5 by 7 capitals. Each digit describes one vertical stroke.
letters = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789",
    ("7e0909097e", "7f49494936", "3e41414122", "7f4141221c", "7f49494941", "7f09090901",
     "3e4141493a", "7f0808087f", "41417f4141", "2040413f01", "7f08142241", "7f40404040",
     "7f020c027f", "7f0408107f", "3e4141413e", "7f09090906", "3e4151215e", "7f09192946",
     "2649494932", "01017f0101", "3f4040403f", "1f2040201f", "7f2018207f", "6314081463",
     "0304780403", "6151494543", "3e4549513e", "00427f4000", "6251494946", "2241494936",
     "1814127f10", "2745454539", "3e49494930", "0161110907", "3649494936", "064949493e")))


def text(width, height, phrase, scale, italic=False):
    out = bytearray(width*height)
    x0 = (width - ((len(phrase)*6-1)*scale))//2
    y0 = (height - 7*scale)//2
    for k, c in enumerate(phrase):
        if c == ' ':
            continue
        for j, bits in enumerate(bytes.fromhex(letters[c])):
            for y in range(7*scale):
                if bits & (1 << (y//scale)):
                    x = x0 + (6*k+j)*scale + ((17-y)//3 if italic else 0)
                    at = (y+y0)*width + x
                    out[at:at+scale] = bytes([17])*scale
    return out


def chrome():
    mask = text(288, 56, "AFTERGLOW", 5, True)
    u, v = bytearray(len(mask)), bytearray(len(mask))
    for i, c in enumerate(mask):
        if c:
            x, y = i % 288, i//288
            dx = (mask[i+2] - mask[i-2]) * 2
            dy = (mask[i+576] - mask[i-576]) * 2
            u[i] = (x + dx) % 128
            v[i] = (y*2 + dy) % 128
    return u, v, mask


def stars():
    img = bytearray(320*180)
    for i in range(len(img)):
        x, y = i % 320, i//320
        p = y + x*0.31 - 133 + 9*sin(x/21)
        falloff = min(1, min(x, 319-x, y, 179-y) / 36)
        h = falloff * exp(-p*p/540) * (sin(0.14*x + y*0.24) + cos(0.1*x - y*0.15) + 2.4)
        img[i] = 3 + min(5, int(h * rng.uniform(0.46, 1.17)))
    for _ in range(760):
        i = rng.randrange(321, len(img)-321)
        img[i] = rng.choice([19, 20, 21, 26, 17])
        if rng.random() < 0.025:
            img[i] = 17
            for j in (-320, -1, 1, 320):
                img[i+j] = 19
    return img


def city():
    img = bytearray([1]) * (320*180)
    for i in range(182):
        img[rng.randrange(320*70)] = rng.choice([8, 19, 20])
    for y in range(128):
        for x in range(320):
            if hypot(x-217, y-70) < 49 and (y < 68 or y % 7 > (y-68)//14):
                img[y*320+x] = 2
    for layer in range(3):
        left = 0
        while left < 320:
            width = rng.randrange(5, 16) + layer*4
            top = rng.randrange(48, 95) + layer*15 + int(18 * sin(left*0.038))
            neon = rng.choice([10, 11, 12, 15])
            for y in range(top, 136):
                for dx in range(width):
                    c = [8, 6, 3][layer]
                    if dx == width-2 and y < top + 14:
                        c = neon
                    if y > top+2 and dx % 3 == 1 and y % 3 == 0 and rng.random() < 0.34:
                        c = rng.choice([neon, 8, 14])
                    img[y*320+(left+dx)%320] = c
            left += width + 1
    for y in range(136, 180):
        for x in range(320):
            c = img[(271-y)*320 + (x+rng.randrange(-3, 4))%320]
            img[y*320+x] = c if rng.random() < 0.5 else 4
    return img


def lens():
    size = 112
    u, v, mask = (bytearray(size**2) for _ in range(3))
    for i in range(size**2):
        x, y = (i % size - 55.5)/56, (i//size - 55.5)/56
        r = hypot(x, y)
        if r > 1:
            continue
        z = sqrt(1-r*r)
        scale = 0.48 + 0.51*r**4
        u[i], v[i] = round(55.5 + 56*x*scale), round(55.5 + 56*y*scale)
        h = (1-z)**2 * (1.35 - 0.6*x - 0.6*y) + max(0, -0.5*x-0.64*y+0.58*z)**45
        if 0.84 < r < 0.91 and y < -0.57 and x < 0 or 0.87 < r < 0.94 and y > 0.55:
            h += 0.78
        mask[i] = 1 if h < 0.16 else 31 - min(4, int(5*h))
    return u, v, mask


def tunnel(x, y):
    a = atan2(y, x)
    d = hypot(x, y)
    return (int(128*a/pi + 13*sin(d/51)) % 256, int(88*log(1+d) + 6*cos(5*a)) % 256)


def circuit(x, y):
    a, b = sorted((abs(x%64-32), abs(y%64-32)))
    if b > 28:
        return 37 + 6*(b-29)
    if a in (8, 10) and b > 15 or b == 25 and a < 11:
        return 67
    if a == 22 or b == 22:
        return 54
    return 78 if a+b < 10 else 40 + (a+b)//5


def facet(x, y):
    d = min(x, y, 63-x-y)
    if d < 0:
        return 0
    if d <= 2:
        return 15-2*d
    if d in (6, 12):
        return 9
    return 3 + ((x*3 + y) >> 5)


def plasma(x, y):
    return int(64 + 15*sin(x*tau/64) + 15*cos(y*tau/128) +
               22*sin(4*cos(x*tau/256) + 3*sin(y*tau/256)))


def build():
    data = bytearray()
    views = []

    def add(w, h, field):
        views.append((len(data), w, h))
        if callable(field):
            field = bytes(field(x, y) for y in range(h) for x in range(w))
        assert len(field) == w*h
        data.extend(field)

    add(320, 180, stars())
    add(320, 180, city())
    polar = [tunnel(x-160, y-90) for y in range(180) for x in range(320)]
    for k in range(2):
        add(320, 180, bytes(pair[k] for pair in polar))
    # Keep the dependent texture with its address fields. Two vertical copies
    # let any starting row expose a full 64-row period as a wrapping view.
    add(64, 128, circuit)
    for field in chrome():
        add(288, 56, field)
    waves = bytes(plasma(x, y) for y in range(256) for x in range(256))
    assert min(waves) > 0  # The solid title skips the zero-threshold dissolve.
    add(256, 256, waves)
    add(320, 90, lambda x, y: int((x-160)*52/(y+6)) % 256)
    add(320, 90, lambda x, y: int(5400/(y+6)) % 256)
    add(64, 64, facet)
    add(128, 128, lambda x, y: 160 + int(y/4 + 4*sin(x*tau/128) + 2*cos(y*tau/32)) % 32)
    for field in lens():
        add(112, 112, field)
    for line in ("C O N S   3 2", "A   V 2   P R O D U C T I O N", "P I X E L   P R O C E S S O R",
                 "D I S P L A Y   C O P P E R", "M U S I C   A N D   C O D E", "A F T E R G L O W"):
        add(224, 12, text(224, 12, line, 1))
    # U19 contributes PB*(y+0.5) to the 16.16 horizontal sample position.
    for phase in range(16):
        offsets = bytearray()
        for y in range(420):
            wave = sin(y*0.16 + tau*phase/16) + 0.54*cos(y*0.8 - tau*phase/8)
            dx = 0 if y < 332 else (y-325)*wave/15
            offsets.extend(pack('<i', round(65536*dx/(y+0.5))))
        add(4, 420, offsets)
    assert len(data) <= 524288 and len(views) == 38
    return views, data.ljust(524288, b'\0')


views, data = build()
with open(sys.argv[1], 'wb') as out:
    out.write(pack('<256I', *colors))
    out.write(pack('<1024i', *(round(1024*sin(i*tau/1024)) for i in range(1024))))
    for view in views:
        out.write(pack('<III', *view))
    for a, b, c in [(0x07092c, 0x921b80, 0xff9262), (0xfffaca, 0xffb648, 0xff3760)]:
        out.write(pack('<360I', *ramp(360, a, b, c)))
    out.write(data)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
