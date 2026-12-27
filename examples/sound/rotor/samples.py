# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Synthesize the PCM bank: a directory of sample points, then signed 16-bit audio at 22,050 Hz."""
from math import exp, pi, sin, tanh, tau
from random import Random
import struct
import sys

HZ = 22050
DIRECTORY_POINTS = 64
GUARD = 8
LOOPS = (6, 12)  # the rotor and the riser
rng = Random(32)


def noise(count, low, high):
    """White noise through one-pole high and low passes. Warm up on a full turn so loops close."""
    white = [rng.uniform(-1, 1) for _ in range(count)]
    slow = fast = 0.0
    out = []
    for turn in range(2):
        out = []
        for value in white:
            fast += high * (value - fast)
            slow += low * (fast - slow)
            out.append(fast - slow)
    return out


def swept(seconds, start, end, bend, decay):
    phase, out = 0.0, []
    for n in range(int(seconds * HZ)):
        t = n / HZ
        phase += (end + (start - end) * exp(-t * bend)) / HZ
        out.append(sin(tau * phase) * exp(-t * decay))
    return out


def burst(seconds, low, high, decay):
    count = int(seconds * HZ)
    return [v * exp(-n / HZ * decay) for n, v in enumerate(noise(count, low, high))]


def mix(*parts):
    out = [0.0] * max(len(audio) for audio, _ in parts)
    for audio, gain in parts:
        for n, value in enumerate(audio):
            out[n] += value * gain
    return out


def rotor():
    """Four blade passes in 0.4 s: one per sixteenth note at 150 BPM."""
    count = 8820
    wash = noise(count, 0.01, 0.16)
    out = []
    for n in range(count):
        pass_time = (n % 2205) / 2205
        blade = exp(-pass_time * 7) * min(1, pass_time * 30)
        thump = sin(tau * 5 * pass_time) * blade
        whine = sin(tau * 340 * n / count) + 0.5 * sin(tau * 510 * n / count)
        out.append(0.8 * thump + wash[n] * (0.35 + 2.2 * blade) + 0.025 * whine)
    return out


def brass():
    out = []
    for n in range(int(0.7 * HZ)):
        t = n / HZ
        value = 0.0
        for detune in (0.9965, 1.0035):
            for k in range(1, 19):
                bright = exp(-(k - 1) * (0.05 + 0.5 * t))
                value += sin(tau * 261.626 * detune * k * t) * bright / k
        out.append(value * min(1, t * 110) * exp(-t * 4.5))
    return out


def pluck():
    period = 84
    line = [rng.uniform(-1, 1) for _ in range(period)]
    offset = sum(line) / period
    line = [v - offset for v in line]
    out = []
    for n in range(int(0.5 * HZ)):
        value = line[n % period]
        line[n % period] = 0.497 * (value + line[(n + 1) % period])
        out.append(value)
    return out


def drive():
    """Two detuned saws and a sub, pushed into a soft clipper."""
    out = []
    for n in range(int(0.4 * HZ)):
        t = n / HZ
        value = 0.6 * sin(tau * 130.813 * t)
        for detune in (0.996, 1.004):
            value += sum(sin(tau * 261.626 * detune * k * t) / k for k in range(1, 22))
        out.append(tanh(1.9 * value) * min(1, t * 400) * exp(-t * 5))
    return out


def boom():
    """A long sub drop under a short crack, for the first beat of a part."""
    return mix((swept(1.3, 120, 34, 7, 2.6), 1), (burst(0.12, 0.05, 0.5, 40), 0.5))


def riser():
    """Half a second of turbine: harmonics on the loop's own grid over tuned noise."""
    count = HZ // 2
    wash = noise(count, 0.12, 0.5)
    out = []
    for n in range(count):
        value = sum(sin(tau * k * 110 * n / HZ) / k for k in range(1, 30))
        out.append(0.5 * value + 1.4 * wash[n] * (1 + 0.5 * sin(tau * 16 * n / count)))
    return out


def finish(audio, looped):
    peak = max(abs(v) for v in audio)
    tail = min(300, len(audio) // 4)
    points = []
    for n, value in enumerate(audio):
        left = len(audio) - n
        fade = 1.0 if looped or left > tail else sin(pi / 2 * left / tail)
        points.append(round(value / peak * fade * 30000))
    return points


bank = [
    mix((swept(0.26, 190, 47, 38, 11), 1), (burst(0.02, 0.1, 0.9, 200), 0.35)),
    mix((swept(0.24, 260, 180, 30, 22), 0.5), (burst(0.24, 0.12, 0.85, 17), 0.8)),
    burst(0.05, 0.7, 1.0, 80),
    burst(0.22, 0.6, 1.0, 14),
    mix((swept(0.38, 210, 96, 14, 9), 1), (burst(0.05, 0.1, 0.5, 80), 0.3)),
    burst(1.5, 0.4, 1.0, 3.2),
    rotor(),
    brass(),
    pluck(),
    drive(),
    boom(),
    burst(1.1, 0.3, 1.0, 4.2)[::-1],
    riser(),
]
directory, points = [], []
for number, audio in enumerate(bank):
    first = DIRECTORY_POINTS + len(points)
    points += finish(audio, number in LOOPS)
    directory += [first, DIRECTORY_POINTS + len(points) - 1]
    points += [0] * (GUARD - len(points) % 2)
points += [0] * (len(points) % 2)
directory += [0] * (DIRECTORY_POINTS // 2 - len(directory))
with open(sys.argv[1], "wb") as output:
    output.write(struct.pack("<32I", *directory) + struct.pack(f"<{len(points)}h", *points))
