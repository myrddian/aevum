# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""AFTERGLOW, 90 bars at 120 BPM. Render an original signed PCM score for LIBSND."""
from array import array
from functools import lru_cache
from math import exp, sin, tanh, tau
from random import Random
import sys

RATE = 11025
BAR = 2 * RATE
END = 90 * BAR
CUTS = (0, 8, 18, 28, 38, 48, 60, 72, 82, 90)
rng = Random(0xa67)
mix = array('f', [0]) * (END + 4 * RATE)
# Bass note, then an open voicing above it.
HARMONY = ((38, 53, 57, 60, 64), (34, 53, 57, 62, 65),
           (41, 53, 57, 60, 67), (36, 52, 55, 60, 62),
           (31, 50, 53, 57, 58), (33, 52, 55, 61, 64))
MELODY = ((0, 2, 3), (3, 1, 2), (6, 3, 4), (11, 2, 2), (14, 0, 2))


@lru_cache(None)
def sound(kind, note=0, steps=4):
    hz = 440 * 2 ** ((note - 69) / 12)
    length = steps / 8
    result = array('f')
    prev = 0
    for i in range(round(length * RATE)):
        t = i / RATE
        p = tau * t * hz
        if kind == 'kick':
            v = sin(tau * (49*t + 2.35*(1-exp(-64*t)))) * exp(-9*t)
        elif kind in ('snare', 'hat', 'air'):
            n = rng.uniform(-1, 1)
            hp = n - prev
            prev = n
            if kind == 'snare':
                v = (0.66*n + 0.28*hp)*exp(-15*t) + 0.56*sin(191*tau*t)*exp(-30*t)
            elif kind == 'hat':
                v = hp * exp(-25*t)
            else:
                v = hp * (t/length)**3
        elif kind == 'bass':
            v = (sin(p) + 0.4*sin(2*p) + 0.17*sin(3*p)) * exp(-3.5*t)
        elif kind == 'pad':
            v = (sin(p) + 0.62*sin(p*1.004) + 0.28*sin(p*2.001)) * min(1, 3*t)
            v *= min(1, (length-t)*1.3) * (0.75 - 0.21*sin(tau*2*t + 0.9))
        elif kind == 'lead':
            a = p + 0.11*sin(5.5*tau*t)
            v = (sin(a) + 0.35*sin(2*a) + 0.18*sin(3*a) + 0.32*sin(a*0.996))*exp(-2*t)
        else:
            v = sin(p + 1.45*sin(p*2)*exp(-13*t)) * exp(-8*t)
        result.append(v * min(1, t*900, (length-t)*65))
    return result


def hit(bar, step, gain, kind, note=0, steps=4):
    at = bar * BAR + round(step * BAR / 16)
    for i, value in enumerate(sound(kind, note, steps)):
        if at+i < END:
            mix[at+i] += value * gain


def drums(b, section, last):
    if section in (0, 6, 8):
        if section == 6 and b >= 64:
            hit(b, 0, 0.53, 'kick')
            hit(b, 8, 0.38, 'snare')
        return
    for s in (0, 4, 8, 12):
        hit(b, s, 0.73, 'kick')
        if s % 8 and section != 1:
            hit(b, s, 0.36, 'snare')
            hit(b, s + 0.32, 0.12, 'snare')
        hit(b, s + 2, 0.16, 'hat', steps=2)
        if section in (2, 5, 7):
            hit(b, s + 3, 0.065, 'hat', steps=1)
    if last:
        for s in range(12, 16):
            hit(b, s, (s-10)*0.073, 'snare', steps=2)


def arrange(b, section):
    local = b - CUTS[section]
    last = b == CUTS[section+1]-1
    progression = (0, 1, 2, 3, 0, 1, 4, 5)
    root, *notes = HARMONY[0 if b >= 88 else progression[local % 8]]
    drums(b, section, last)
    if section not in (2, 5):
        for n in notes:
            hit(b, 0, 0.088, 'pad', n, 20)
    if section not in (0, 6, 8):
        for s in (0, 3, 6, 8, 10, 14):
            hit(b, s, 0.36, 'bass', root + (12 if s in (6, 14) else 0), 2)
    if 2 <= b < 88:
        order = (0, 2, 1, 3, 0, 1, 3, 2)
        stride = (4, 2, 1, 2, 2, 1, 4, 1, 4)[section]
        for s in range(0, 16, stride):
            n = notes[order[(s//stride + local) % 8]] + (12 if s % 4 == 2 else 0)
            hit(b, s, 0.14, 'pluck', n)
            hit(b, s+3, 0.052, 'pluck', n)
    if section in (3, 4, 6, 7, 8) and b < 88:
        for s, degree, length in MELODY:
            n = notes[(degree + local//2) % 4] + 12
            hit(b, s, 0.19, 'lead', n, length)
            hit(b, s+3, 0.068, 'lead', n, length)
            hit(b, s+6, 0.029, 'lead', n, length)
    if last and section < 8:
        hit(b, 0, 0.19, 'air', steps=16)


for section in range(len(CUTS)-1):
    for bar in range(CUTS[section], CUTS[section+1]):
        arrange(bar, section)

# One second of silence keeps the channel handle valid while the last frame drains.
with open(sys.argv[1], 'wb') as out:
    out.write(bytes(round(122 * tanh(1.55 * mix[i]) * min(1, i / RATE, (END-i)/(4*RATE))) & 255
                    for i in range(END)))
    out.write(bytes(RATE))

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
