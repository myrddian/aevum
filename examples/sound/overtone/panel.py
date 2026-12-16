# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Build the indexed panel and off-screen tiles from the system font."""
from math import sin, pi
from pathlib import Path
import struct
import sys

font = Path(sys.argv[2]).read_bytes()
pixels = bytearray(640*720)
colors = [0x0c1120, 0x151f32, 0x21304a, 0x30445e, 0x8198ae, 0xb2c5da, 0xeff5fc,
          0x64efcf, 0xc1a4ff, 0xffa775, 0x223f46, 0x272442, 0x191b2b, 0xd9e5f0,
          0x486582, 0xffdb95, 0x1d3341, 0x122b32]


def box(x, y, w, h, color, r=0):
    for row in range(h):
        inset = max(0, r-min(row, h-row-1))
        pos = (y+row)*640+x+inset
        pixels[pos:pos+w-2*inset] = bytes([color])*(w-2*inset)


def text(x, y, value, color, scale=1):
    for letter in value:
        for row in range(16):
            bits = font[ord(letter)*16+row]
            for col in range(8):
                if bits & (128 >> col):
                    box(x+col*scale, y+row*scale, scale, scale, color)
        x += 8*scale


def title():
    for j, height in enumerate([9, 17, 30, 20, 13, 23, 36, 14]):
        box(20+5*j, 34-height//2, 3, height, 7 if j < 5 else 8, 1)
    text(72, 18, "OVERTONE", 6, 2)
    text(220, 19, "FM SYNTHESIZER", 7)
    text(220, 35, "DSP 02 / 8 VOICES", 4)
    for i in range(226):
        a = i*pi/56
        for j, color in enumerate([3, 14, 8, 7]):
            h = sin(a + j*.39 + 1.6*sin(3*a)) * 16 * sin(a/4)
            box(396+i, 33+int(h), 1, 2, color)
    for i, name in enumerate(["GLASS", "TINES", "REED", "BLOOM", "ALLOY", "WIRE"]):
        x = 20+101*i
        for y, bg, fg, label in [(65, 2, 5, 4), (480, 7, 0, 10)]:
            box(x, y, 95, 30, bg, 4)
            text(x+11, y+7, str(i+1), label)
            text(x+32, y+7, name, fg)


def sequence():
    box(20, 109, 600, 114, 1, 5)
    text(32, 117, "100 BPM", 6)
    text(137, 117, "HARMONY", 4)
    for i, chord in enumerate(["F#m9", "Dmaj9", "Amaj7", "E6/9"]):
        box(80*i, 518, 64, 16, 1)
        text(80*i, 518, chord, 8)
    for i, state in enumerate(["PLAY", "HOLD", "TOUR", "LOCK"]):
        box(328+64*i, 518, 56, 16, 1)
        text(328+64*i, 518, state, 7 if not i % 2 else 9)
    text(392, 117, "M", 4)
    text(478, 117, "SPACE", 4)
    for i, label in enumerate(["LEAD", "PAD", "BASS"]):
        text(32, [152, 178, 196][i], label, [7, 8, 9][i])
    for i in range(16):
        x = 83+33*i
        box(x, 143, 30, 35, 2 if i % 4 else 3, 2)
        box(x, 182, 30, 9, 11, 1)
        box(x, 196, 30, 15, 2, 1)
    box(0, 541, 30, 35, 10, 2)
    box(0, 541, 30, 2, 7)


def controls():
    text(20, 233, "VOICE EDIT", 6)
    text(285, 233, "[ ] SELECT    - + ADJUST    Z X C V BYPASS", 5)
    for i, name in enumerate(["ATTACK", "DECAY", "SUST", "REL", "FM", "FILTER", "DELAY", "REVERB"]):
        x = 20+76*i
        color = 8 if i < 4 else 7 if i < 6 else 9
        for y, bg, fg in [(258, 1, 5), (580, 2, 6)]:
            box(x, y, 68, 62, bg, 4)
            text(x+34-4*len(name), y+6, name, fg)
            if y == 580:
                box(x+7, y, 54, 2, color)
            for j in range(16):
                box(x+10+3*j, y+31, 2, 17, 3)
                box(x+10+3*j, 648, 2, 17, color)
    for j, name in enumerate(["Z   FM", "X   FILTER", "C   DELAY", "V   REVERB"]):
        x = 20+152*j
        for y, bg, fg in [(332, 10, 7), (676, 1, 4)]:
            box(x, y, 144, 26, bg, 3)
            box(x+12, y+10, 6, 6, fg, 1)
            text(x+32, y+5, name, fg)


def keyboard():
    for j, key in enumerate("ASDFGHJK"):
        x = 20+75*j
        box(x, 370, 73, 70, 4, 3)
        box(x, 370, 73, 66, 13, 3)
        text(x+33, 416, key, 2)
    for j, key in enumerate("WE TYU "):
        if key != " ":
            x = 72+75*j
            box(x, 370, 44, 41, 0, 3)
            box(x+3, 370, 38, 36, 2, 2)
            text(x+18, 383, key, 5)
    text(20, 451, "1-6 PATCH    M AUTO TOUR    SPACE SEQUENCE    A-K PLAY", 5)
    text(573, 451, "Q QUIT", 4)


title()
sequence()
controls()
keyboard()
assert len(pixels) == 640*720
Path(sys.argv[1]).write_bytes(struct.pack("<256I", *(colors+[0]*(256-len(colors)))) + pixels)
