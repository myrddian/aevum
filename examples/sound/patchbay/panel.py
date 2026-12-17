# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Render the keyboard-driven matrix and offscreen control tiles."""
from pathlib import Path
import math
import struct
import sys

font = Path(sys.argv[2]).read_bytes()
pixels = bytearray(640*688)
palette = [0x0b1017, 0x151e29, 0x233141, 0x35465a, 0x576e80, 0x87a0af, 0xc2d1da,
           0xf7f6ea, 0x6be3c6, 0xffb364, 0xa895fa, 0xfe7976, 0x163c3d, 0x302849,
           0x3e3027, 0x293944, 0x101922, 0x243843]


def box(x, y, w, h, color, r=0):
    assert x >= 0 and y >= 0 and x+w <= 640 and y+h <= 688
    for row in range(h):
        n = max(0, r-min(row, h-row-1))
        start = (y+row)*640+x+n
        pixels[start:start+w-2*n] = bytes([color])*(w-2*n)


def label(x, y, text, color, scale=1):
    for ch in text:
        for row in range(16):
            bits = font[ord(ch)*16+row]
            for col in range(8):
                if bits & (128 >> col):
                    box(x+col*scale, y+row*scale, scale, scale, color)
        x += 8*scale


def header():
    for k, c in enumerate([8, 10, 9]):
        x = 17+k*11
        box(x, 13+6*k, 7, 21, c, 3)
        box(x+2, 16+6*k, 3, 3, 0, 1)
    label(61, 12, "PATCHBAY", 7, 2)
    label(210, 12, "MODULAR / 08", 8)
    label(210, 29, "PP64   GUS   DSP", 5)
    label(406, 12, "DSP CLOCKS", 6)
    label(541, 12, "/1280 FREE", 5)
    box(406, 34, 214, 6, 2, 2)
    for i, name in enumerate(["SUNDIAL", "TIDELINE", "CIRCUIT", "CHIMES"]):
        x = 16+154*i
        for y, bg, fg in [(58, 2, 6), (480, 8, 0)]:
            box(x, y, 146, 28, bg, 4)
            label(x+13, y+6, str(i+1), 4 if y == 58 else 12)
            label(x+38, y+6, name, fg)
    for i in range(10):
        label(i*8, 516, str(i), 7)


def matrix():
    box(16, 98, 352, 288, 1, 5)
    label(30, 105, "Z  ROUTING", 8)
    label(196, 105, "SOURCE  /  COLUMN", 5)
    label(30, 130, "INPUT", 5)
    names = ["A", "B", "LFO", "ENV", "MIX", "RM", "FLD", "LP"]
    for i, name in enumerate(names):
        label(134+30*i-4*len(name), 130, name, [8,8,10,10,9,9,9,8][i])
    rows = ["A PHASE", "B PHASE", "MIX 1", "MIX 2", "RING 1",
            "RING 2", "FOLD IN", "LP IN", "LP MOD", "OUTPUT"]
    for j, name in enumerate(rows):
        y = 150+23*j
        label(30, y+1, name, 7 if j == 9 else 6)
        for i in range(8):
            x = 122+30*i
            box(x, y, 24, 18, 2 if j%2 else 15, 3)
            box(x+10, y+7, 4, 4, 4, 1)
            if i == [0, 1, 4, 4, 5, 5, 6, 7, 7, -1][j]:
                box(x, y, 24, 18, 16, 3)
    for i, c in enumerate([8,8,10,10,9,9,9,8]):
        x = 100+30*i
        box(x, 516, 24, 18, c, 3)
        box(x+7, 520, 10, 10, 0, 4)
        box(x+10, 523, 4, 4, c, 1)


def editor():
    box(380, 98, 244, 121, 1, 5)
    label(394, 105, "X  DRAW A", 10)
    label(512, 105, "16 POINTS", 5)
    box(396, 128, 212, 80, 16, 2)
    for i in range(17):
        box(398+i*13, 130, 1, 76, 2)
    for i in range(5):
        box(396, 132+18*i, 212, 1, 2 if i != 2 else 3)
    box(380, 230, 244, 156, 1, 5)
    label(394, 236, "C  CONTROLS", 9)
    for i, name in enumerate(["PM DEPTH", "B RATIO", "LFO RATE", "CUTOFF",
                              "RESO", "RELEASE", "ECHO", "PP WARP"]):
        y = 256+15*i
        label(402, y, name, 6)
        for n in range(16):
            box(486+8*n, y+4, 6, 8, 3)
    for n in range(16):
        box(352+8*n, 516, 6, 8, 9)
    for i, name in enumerate(["LIVE", "EDIT / P APPLY", "LOOP / R UNDO",
                              "NO AUDIO PATH", "OVER BUDGET", "COMPILING"]):
        x, y = 160*(i%3), 545+24*(i//3)
        box(x, y, 148, 22, 1, 3)
        label(x+10, y+3, name, [8,9,11,11,11,10][i])
    for i, name in enumerate(["PLAY", "STOP", "GUS ON", "GUS OFF"]):
        x = 82*i
        label(x, 598, name, 8 if not i%2 else 5)
    for i, name in enumerate(["ARROWS MOVE    ENTER CONNECT", "L/R POINT    U/D HEIGHT",
                              "U/D SELECT    L/R ADJUST"]):
        label(0, 620+i*20, name, [8,10,9][i])
    label(169, 400, "SPACE", 5)
    label(301, 400, "V", 5)
    label(16, 451, "Z/X/C SECTION   P APPLY   R REVERT   A-K PLAY   1-4 PATCH", 5)
    label(576, 451, "Q QUIT", 6)
    label(320, 427, "A DRAW   B SINE   RM RING   FLD FOLD", 6)


header()
matrix()
editor()
sine = bytes(128+round(120*math.sin(math.tau*i/512)) for i in range(512))
colors = struct.pack("<256I", *(palette+[0]*(256-len(palette))))
Path(sys.argv[1]).write_bytes(sine+colors+pixels)
