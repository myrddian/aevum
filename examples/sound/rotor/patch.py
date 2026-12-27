# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Write the Night Rotor DSP patch: eight voices, a control stream and four effect lanes."""
from math import exp, pi, sin, tanh, tau
from pathlib import Path
import re
import sys

HERE = Path(__file__).parent
STEP = 4410  # one sixteenth, as in rotor.h
RING = 32768

# patch.h is the one list of parameter numbers. Voices own 0 to 27 of their 32
# words. The last four words of each voice hold the 32 global parameters.
NAMES = {}
for group in re.findall(r"enum \{(.*?)\};", (HERE / "patch.h").read_text(), re.S):
    NAMES.update({name: n for n, name in enumerate(re.findall(r"[A-Z]\w*", group))})
# Control words that the voices and effects read, as 16 * lane + index.
NAMES.update(C_VIBRATO=1, C_PHASE_LEFT=3, C_PUMP=17, C_PHASE_RIGHT=35, C_SWEEP=50)


def whole(name):
    n = NAMES[name]
    return n // 4 * 32 + 28 + n % 4


def saw(harmonics):
    """A band-limited saw. The sine window on the partials removes the overshoot."""
    def wave(turn):
        return sum(sin(tau * k * turn) / k * sin(pi * k / (harmonics + 1)) / (pi * k / (harmonics + 1))
                   for k in range(1, harmonics + 1))
    return wave


def curve(push):
    """A saturator addressed by a signed sample: the upper half holds negative input."""
    def wave(turn):
        return tanh(push * (2 * turn - (2 if turn >= 0.5 else 0))) / tanh(push)
    return wave


def tables():
    waves = [
        (lambda t: sin(tau * t), 32000),
        (saw(90), 27000),
        (saw(20), 27000),
        (saw(36), 27000),
        (curve(3.2), 30000),
        (curve(1.5), 31000),
        # The kick's space: gone at the beat, back within an eighth.
        (lambda t: min(1, t * 60) * exp(-t * 7) * (1 - t), 32000),
        # One rotor blade passing.
        (lambda t: 0.5 - 0.5 * sin(tau * (t + 0.25)), 32000),
    ]
    for bank, (wave, peak) in enumerate(waves):
        values = [wave(n / 512) for n in range(512)]
        scale = peak / max(map(abs, values))
        for n, value in enumerate(values):
            print(f".wave {512 * bank + n}, {round(value * scale)}")


def phaser_lfo(quarter):
    ops = ["LOAD R1, 2", f"PARAM R2, {whole('PHASER_RATE')}", "ADD R1, R1, R2", "STORE R1, 2"]
    if quarter:
        ops += ["LIT R2, 4194303", "ADD R1, R1, R2"]
    return ops + ["WAVE R1, R1, 0", f"PARAM R2, {whole('PHASER_DEPTH')}", "MUL R1, R1, R2",
                  f"PARAM R2, {whole('PHASER_CENTRE')}", "ADD R1, R1, R2", "STORE R1, 3"]


def control():
    vibrato = ["LOAD R1, 0", f"PARAM R2, {whole('VIBRATO_RATE')}", "ADD R1, R1, R2", "STORE R1, 0",
               "WAVE R1, R1, 0", "STORE R1, 1"]
    # One turn is a beat. Four blades pass in it, one for each sixteenth.
    pump = ["LOAD R1, 0", f"PARAM R2, {whole('BEAT_RATE')}", "ADD R1, R1, R2", "STORE R1, 0",
            "WAVE R2, R1, 6", f"PARAM R3, {whole('DUCK')}", "MUL R2, R2, R3",
            "SHL R1, R1, 2", "WAVE R1, R1, 7", f"PARAM R3, {whole('BLADES')}", "MUL R1, R1, R3",
            "ADD R1, R1, R2", "CLIP R1, R1", "STORE R1, 1"]
    # A filter offset that takes 50 ms to follow the score, plus a slow drift.
    sweep = ["LOAD R1, 0", f"PARAM R2, {whole('SWEEP_TO')}", "SUB R2, R2, R1", "ASR R2, R2, 11",
             "ADD R1, R1, R2", "STORE R1, 0", "ASR R1, R1, 7",
             "LOAD R2, 1", f"PARAM R3, {whole('DRIFT_RATE')}", "ADD R2, R2, R3", "STORE R2, 1",
             "WAVE R2, R2, 0", "ASR R2, R2, 6", "ADD R1, R1, R2", "STORE R1, 2"]
    return [vibrato + phaser_lfo(False), pump, phaser_lfo(True), sweep]


class Line:
    """One delay line in the odd half of the ring. The even half holds the echo."""
    top = RING - 1

    def __init__(self, frames):
        self.write, self.frames = Line.top, frames
        Line.top -= 2 * frames + 2
        assert Line.top > 0

    def tap(self, frames):
        assert 0 < frames <= self.frames
        return self.write - 2 * frames

    @property
    def end(self):
        return self.tap(self.frames)


def allpass(line):
    """Diffuse R1 with the gain in R7."""
    return [f"DREAD R2, {line.end}", "MUL R3, R2, R7", "SUB R1, R1, R3", "CLIP R1, R1",
            f"DWRITE R1, {line.write}", "MUL R3, R1, R7", "ADD R1, R2, R3", ]


def tank(side, diffusers, spread, line, other):
    """Half of a plate reverb. Each half feeds the other through a damped line."""
    ops = [f"INPUT R1, {side}", "ASR R1, R1, 2", "LOAD R2, 0", "SUB R3, R1, R2", "ASR R3, R3, 5",
           "ADD R2, R2, R3", "STORE R2, 0", "SUB R1, R1, R2", "CLIP R1, R1", "ADD R6, R1, R0",
           "LIT R7, 20500"]
    for diffuser in diffusers:
        ops += allpass(diffuser)
    ops += [f"DREAD R2, {other.end}", f"PARAM R3, {whole('ROOM_DECAY')}", "MUL R2, R2, R3",
            "ADD R1, R1, R2", "CLIP R1, R1"]
    return ops + allpass(spread) + [
        "LOAD R2, 2", "SUB R3, R1, R2", "ASR R3, R3, 1", "ADD R2, R2, R3", "STORE R2, 2",
        "CLIP R2, R2", f"DWRITE R2, {line.write}"]


# The echo repeats on the left after two steps and on the right after three.
ECHO_LEFT = RING - 2 * 2 * STEP
ECHO_RIGHT = RING - 2 * 3 * STEP
GAIN = 3000  # an unused even address that carries the compressor's gain


def echo():
    return [f"DREAD R1, {ECHO_RIGHT}", f"PARAM R2, {whole('ECHO_FEEDBACK')}", "MUL R1, R1, R2",
            "ADD R1, R1, R6", "CLIP R1, R1", "DWRITE R1, 0",
            f"DREAD R1, {ECHO_LEFT}", "LOAD R2, 3", "ADD R1, R1, R2", "ASR R1, R1, 1",
            "STORE R1, 3", f"DWRITE R1, {ECHO_LEFT}"]


def compressor():
    """Follow the peaks of the right input and publish a smoothed gain."""
    return ["INPUT R1, 1", "ASR R1, R1, 1", "CLIP R1, R1", "LT R1, R0", "SUB R2, R0, R1",
            "SEL R1, R2, R1", "LOAD R2, 3", "LT R2, R1", "SEL R2, R1, R2", "RAMP R2, R2, R0, 3",
            "STORE R2, 3", f"PARAM R3, {whole('SQUEEZE')}", "MUL R2, R2, R3", "LOAD R3, 4",
            "SUB R2, R2, R3", "ASR R2, R2, 7", "ADD R3, R3, R2", "STORE R3, 4", f"DWRITE R3, {GAIN}"]


def output(side, taps):
    """Phaser, echo and room returns, then the compressor and the soft clipper."""
    ops = [f"INPUT R1, {side}", "ASR R1, R1, 1", "CLIP R1, R1", "ASR R2, R1, 1",
           f"CONTROL R7, {NAMES['C_PHASE_RIGHT' if side else 'C_PHASE_LEFT']}"]
    for stage in range(4):
        ops += [f"LOAD R3, {stage}", "MUL R4, R2, R7", "ADD R4, R4, R3", "MUL R3, R4, R7",
                "SUB R3, R2, R3", f"STORE R3, {stage}"]
        # The next stage takes this one's output from R4 without a copy.
        ops[-6:] = [op.replace("R2", "R9").replace("R4", "R2").replace("R9", "R4") if stage & 1 else op
                    for op in ops[-6:]]
    ops += [f"PARAM R3, {whole('PHASER')}", "MUL R2, R2, R3", "SHL R2, R2, 1", "ADD R1, R1, R2",
            f"DREAD R2, {ECHO_RIGHT if side else ECHO_LEFT}", f"PARAM R3, {whole('ECHO')}",
            "MUL R2, R2, R3", "ADD R1, R1, R2"]
    ops += [f"DREAD R{n + 2}, {tap}" for n, tap in enumerate(taps)]
    return ops + ["ADD R2, R2, R3", "SUB R2, R2, R4", "CLIP R2, R2", f"PARAM R3, {whole('ROOM')}",
                  "MUL R2, R2, R3", "ADD R1, R1, R2", "CLIP R1, R1",
                  f"DREAD R3, {GAIN - 2}", "MUL R3, R1, R3", "SUB R1, R1, R3",
                  f"PARAM R3, {whole('MASTER')}", "MUL R1, R1, R3", "SHL R1, R1, 8", "WAVE R1, R1, 5",
                  "RIGHT R1" if side else "LEFT R1"]


def effects():
    left = [Line(241), Line(397)], Line(907), Line(5101)
    right = [Line(311)], Line(1151), Line(5749)
    return [output(0, [right[2].tap(1187), right[2].tap(4273), left[2].tap(2801)]),
            output(1, [left[2].tap(1409), left[2].tap(3907), right[2].tap(3089)]),
            tank(0, *left, right[2]) + echo(),
            tank(1, *right, left[2]) + compressor()]


def stream(name, lanes, length):
    """Interleave four lanes. Lane i takes every fourth instruction from i."""
    longest = max(map(len, lanes))
    if longest > length:
        sys.exit(f"{name}: a lane has {longest} instructions for {length} slots")
    print(name)
    for slot in range(length):
        for lane in lanes:
            print("    " + (lane[slot] if slot < len(lane) else "NOP"))


print(".version 2\n.patch 0x524f5401\n.voices 8")
tables()
voice = (HERE / "voice.asm").read_text()
print(re.sub(r"\{(\w+)\}", lambda name: str(NAMES[name[1]]), voice))
stream(".control", control(), 16)
stream(".fx", effects(), 56)
