# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Build the star chart, sprite sheet, softened gravity field and five starting states."""
import math
from pathlib import Path
import random
import struct
import sys

W = 640
H = 800
PI = math.pi
SEED = 6432
rng = random.Random(SEED)
font = Path(sys.argv[2]).read_bytes()
pixels = bytearray(W * H)
names = ["GENESIS", "ACCRETION", "COLLISION", "SINGULARITY", "CHAOS"]


def rgb(r, g, b):
    return (min(255, int(r)) << 16) | (min(255, int(g)) << 8) | min(255, int(b))


def palette():
    # A keyed OR blit preserves all four bits of sky, with two bits per light.
    dark = [0x050712, 0x080c1e, 0x0d122a, 0x121a36, 0x182149, 0x242855,
            0x332d64, 0x483672, 0x603e80, 0x814990, 0xa55ca2, 0x506688,
            0x859cc2, 0xbdd5ea, 0xe6efff, 0xffffff]
    blue = [(0, 0, 0), (0, 47, 88), (14, 174, 230), (154, 248, 255)]
    gold = [(0, 0, 0), (95, 23, 19), (246, 89, 30), (255, 202, 99)]
    colors = dark[:]
    for i in range(16, 256):
        a = blue[(i >> 4) & 3]
        b = gold[i >> 6]
        base = dark[i & 15]
        colors.append(rgb(*(a[j] + b[j] + ((base >> (16 - 8*j)) & 255) for j in range(3))))
    return colors


def dot(x, y, c):
    if 0 <= x < W and 0 <= y < H:
        pixels[y * W + x] = c


def rect(x, y, w, h, c):
    for row in range(y, y+h):
        pixels[row*W+x:row*W+x+w] = bytes([c]) * w


def text(x, y, value, c, spacing=8, scale=1):
    for ch in value:
        for row in range(16):
            mask = font[ord(ch)*16+row]
            for col in range(8):
                if mask & (128 >> col):
                    rect(x+col*scale, y+row*scale, scale, scale, c)
        x += spacing


def orbit(cx, cy, rx, ry, angle, color, dots=1):
    for i in range(0, int(rx*8), dots):
        t = 2*PI*i/int(rx*8)
        u, v = rx*math.cos(t), ry*math.sin(t)
        dot(round(cx+u*math.cos(angle)-v*math.sin(angle)),
            round(cy+v*math.cos(angle)+u*math.sin(angle)), color)


def sky():
    # Continuous, warped ridges behind the galactic plane.
    for y in range(60, 420):
        for x in range(W):
            u, v = x-320, y-240
            a = v + .34*u + 22*math.sin(.018*u) + 10*math.cos(.032*v)
            b = a + 8*math.sin(.055*u+.16*a) + 3*math.cos(.19*u-.32*a)
            haze = (3.3 + 1.6*math.sin(.029*u+.065*b) + 1.7*math.cos(.023*u-.06*b))
            haze *= math.exp(-((b/59)**2 + (u/266)**2))
            haze += 1.8*math.exp(-((v/139)**2+(u/315)**2))
            dot(x, y, 1 + int(haze+rng.random()*.86))
    for _ in range(2600):
        x, y = rng.randrange(640), rng.randrange(60, 420)
        dot(x, y, rng.choice((4, 5, 6, 11, 11, 12, 13)))
    for _ in range(39):
        x, y = rng.randrange(8, 632), rng.randrange(68, 412)
        for d in range(-3, 4):
            dot(x+d, y, 14-abs(d))
            dot(x, y+d, 14-abs(d))
        dot(x, y, 15)
    for x in (10, 629):
        for y in range(80, 401, 10):
            rect(x if x == 10 else x-4, y, 5 if y % 40 == 0 else 2, 1, 12)
    for y in (60, 419):
        for x in range(20, 622, 20):
            rect(x, y, 1, 2, 11)


def panel():
    orbit(36, 30, 24, 9, -.56, 240)
    orbit(36, 30, 15, 15, 0, 32)
    rect(33, 27, 7, 7, 15)
    rect(51, 13, 4, 4, 192)
    text(76, 14, "GRAVITAS", 15, 21, 2)
    rect(257, 17, 1, 26, 11)
    text(276, 10, "128 BODIES", 48)
    text(276, 31, "PP64  /  4 LANES", 12)
    rect(0, 58, W, 2, 4)
    rect(0, 420, W, 2, 4)
    for i, name in enumerate(names):
        x = 12 + i*125
        text(x, 430, str(i+1), 12)
        text(x+17, 430, name, 12)
        row = 480+i*24
        rect(0, row, 116, 24, 4)
        rect(0, row, 116, 2, 48)
        text(7, row+4, str(i+1), 48)
        text(24, row+4, name, 15)
        text(380-len(name)*11, row+4, name, 192, 11)
        text(394, row+4, "0"+str(i+1), 12)
    text(18, 456, "B STATS  C CPU/PP  SPACE PAUSE  R RESET  M AUDIO  Q EXIT", 12)
    text(548, 456, "LIVE", 48)
    text(440, 484, "PAUSED", 192)
    text(440, 508, "MUTED", 12)
    text(440, 532, "CPU   /  SCALAR", 192)
    text(440, 556, "MOVE MOUSE OR ARROWS", 13)
    rect(0, 608, 640, 56, 1)
    for i, label in enumerate(("FPS", "KPAIR/S", "BUILD us", "SEND us", "WAIT us", "FRAME us", "TICK")):
        x = 12+i*90
        text(x, 614, label, 12)
        rect(x, 632, 72, 1, 5)
    text(0, 680, "0123456789.", 48)
    text(100, 680, "0123456789", 192)


def stars():
    # A 4bpp atlas for 12px cells sampled at 2/3 scale. Tile zero is blank.
    packed = bytearray(32768)
    for tile in range(1, 1024):
        dx, dy = (tile & 15) - 8, ((tile >> 4) & 15) - 8
        u, v = ((0, 0), (1, 0), (.707, .707), (0, 1))[tile >> 8]
        for i in range(64):
            x, y = (i & 7) - 3.5 - 2 * dx, (i >> 3) - 3.5 - 2 * dy
            d = x*x + y*y
            tail = -x*u - y*v
            level = 3.6*math.exp(-d/2) + 1.6*math.exp(-d/12)
            if 0 < tail < 8:
                level += 2.5*(1-tail/8)*math.exp(-((x*v-y*u)**2)/.9)
            nibble = 4 if d < .6 else min(3, int(level + .6*rng.random()))
            packed[tile*32 + i//2] |= nibble << ((i & 1)*4)
    return packed


def cores():
    for k in range(3):
        for y in range(-48, 48):
            for x in range(-48, 48):
                r = math.hypot(x, y)
                disc = math.hypot(.9*x-.42*y, 4*(.42*x+.9*y))
                if k == 1 and r < 10:
                    ink = 1
                else:
                    light = 1.5*math.exp(-r*r/350)+2.2*math.exp(-disc*disc/780)
                    light += 3*math.exp(-((r-11)/1.55)**2) if k == 1 else 3*math.exp(-r*r/28)
                    level = min(5, int(light+rng.random()*.7))
                    ink = (0, 64, 128, 192, 208, 240)[level]
                    if k == 2 and level:
                        ink = (0, 16, 32, 48, 112, 240)[level]
                dot(48+k*96+x, 752+y, ink)


def initial(scene):
    for i in range(128):
        angle = i * 2.399963
        u = math.sqrt((i % 64 + .5) / 64)
        r = 19 + u * (92 if scene == 2 else 139)
        cx, cy = 320, 240
        speed = (0.6, 5.6, 3.35, 6.0, 3.3)[scene] * math.sqrt(100/r)
        dx = dy = 0
        if scene == 2:
            sign = 1 if i < 64 else -1
            cx -= sign * 145
            cy += sign * 52
            dx = sign * 1.65
            dy = sign * .1
        stretch = (1.73, 1.28, 1, 1.38, 1.45)[scene]
        x = cx + stretch*r*math.cos(angle)
        y = cy + r*.85*math.sin(angle)
        vx = dx - speed*math.sin(angle)
        vy = dy + speed*math.cos(angle)
        yield struct.pack("<iiii", *(round(v*256) for v in (x, y, vx, vy)))


def build():
    sky()
    panel()
    cores()
    with open(sys.argv[1], "wb") as f:
        f.write(struct.pack("<256I", *palette()))
        for y in range(360):
            g = math.exp(-((y-174)/105)**2)
            f.write(struct.pack("<I", rgb(6+10*g, 9+6*g, 23+23*g)))
        for dy in range(-128, 128):
            for dx in range(-128, 128):
                force = round(5100*dx/(dx*dx+dy*dy+16)**1.5)
                assert -127 <= force <= 127
                f.write(bytes([128+force]))
        for scene in range(5):
            f.writelines(initial(scene))
        f.write(stars())
        f.write(pixels)


if __name__ == "__main__":
    build()
