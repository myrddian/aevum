# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# One Night Rotor voice. patch.py numbers the names in braces and synth.c sends them.
# R6 carries the amplitude and R7 the contour, both from 0 to 32767.
.voice
# A new serial restarts the contour at the top. It then decays to zero.
    PARAM R1, {SERIAL}
    LOAD R2, 0
    STORE R1, 0
    LOAD R7, 1
    LIT R5, 4185600
    LT R2, R1
    SEL R7, R5, R7
    PARAM R1, {FALL}
    WSET R7, R1
    WGET R2, 0
    SUB R7, R7, R2
    STORE R7, 1
    ASR R7, R7, 7

# The level glides to its target: up for a note, to zero for a release.
    LOAD R6, 2
    PARAM R1, {LEVEL}
    SUB R1, R1, R6
    PARAM R2, {SLEW}
    WSET R1, R2
    WGET R1, 0
    ADD R6, R6, R1
    STORE R6, 2
    ASR R6, R6, 7
    PARAM R1, {SUSTAIN}
    PARAM R2, {PUNCH}
    MUL R2, R2, R7
    ADD R1, R1, R2
    MUL R6, R6, R1

# Pitch is four times the phase step. Slide towards the note, then add vibrato.
    PARAM R1, {PITCH}
    LOAD R2, 3
    SUB R1, R1, R2
    PARAM R3, {GLIDE}
    WSET R1, R3
    WGET R1, 0
    ADD R2, R2, R1
    STORE R2, 3
    CONTROL R1, {C_VIBRATO}
    PARAM R3, {VIBRATO}
    MUL R1, R1, R3
    WSET R2, R1
    WGET R1, 0
    ADD R2, R2, R1

# The sine modulator bends both main phases by the contour. It is also the sub.
    PARAM R3, {RATIO_SUB}
    WSET R2, R3
    WGET R3, 0
    LOAD R4, 4
    ADD R4, R4, R3
    STORE R4, 4
    WAVE R5, R4, 0
    MUL R4, R5, R7
    PARAM R3, {BEND}
    MUL R4, R4, R3
    SHL R4, R4, 8

# Oscillator A runs at the note and B at a ratio to it.
    ASR R3, R2, 2
    LOAD R1, 5
    ADD R1, R1, R3
    STORE R1, 5
    PARAM R3, {RATIO_B}
    WSET R2, R3
    WGET R2, 0
    LOAD R3, 6
    ADD R2, R2, R3
    STORE R2, 6
    ADD R1, R1, R4
    ADD R2, R2, R4

# Oscillator C is hard synced: A's phase times a ratio that the contour sweeps.
    ASR R3, R1, 3
    PARAM R4, {SWEEP}
    MUL R4, R4, R7
    SHL R4, R4, 7
    WSET R3, R4
    PARAM R4, {RATIO_C}
    WMAC R3, R4
    WGET R3, 0
    SHL R3, R3, 5
    WAVE R3, R3, 3
    WAVE R1, R1, 1
    WAVE R2, R2, 2
    PARAM R4, {MIX_A}
    SETACC R1, R4
    PARAM R4, {MIX_B}
    MAC R2, R4
    PARAM R4, {MIX_C}
    MAC R3, R4
    PARAM R4, {MIX_SUB}
    MAC R5, R4
    GETACC R1

# Resonant low pass. The global sweep opens every voice together.
    PARAM R2, {CUTOFF}
    PARAM R3, {CONTOUR}
    MUL R3, R3, R7
    ADD R2, R2, R3
    CONTROL R3, {C_SWEEP}
    ADD R2, R2, R3
    LOAD R3, 7
    LOAD R4, 8
    MUL R5, R4, R2
    ADD R3, R3, R5
    CLIP R3, R3
    STORE R3, 7
    PARAM R5, {DAMPING}
    MUL R5, R5, R4
    ADD R5, R5, R3
    SUB R5, R1, R5
    CLIP R5, R5
    MUL R5, R5, R2
    ADD R4, R4, R5
    CLIP R4, R4
    STORE R4, 8

# Table 4 saturates. The grit sets how far into its curve the voice reaches.
    PARAM R2, {GRIT}
    MUL R1, R3, R2
    SHL R1, R1, 8
    WAVE R1, R1, 4

# PUMP is negative: the beat and the rotor blades take level away.
    CONTROL R2, {C_PUMP}
    PARAM R3, {PUMP}
    MUL R2, R2, R3
    MUL R2, R2, R6
    ADD R6, R6, R2
    MUL R1, R1, R6
    PARAM R2, {LEFT}
    MUL R2, R1, R2
    LEFT R2
    PARAM R2, {RIGHT}
    MUL R2, R1, R2
    RIGHT R2
