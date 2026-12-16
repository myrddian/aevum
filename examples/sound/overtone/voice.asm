# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# Local parameters are numbered in music.c. R6 and R7 carry the amp
# and brightness contours. Keep 7 guard bits until the last multiply.
.voice
    PARAM R1, 4
    LOAD R2, 0
    STORE R1, 0
    LOAD R3, 1
    LOAD R6, 2
    LOAD R7, 3
    LIT R4, 1
    LIT R5, 4185600
    LT R2, R1
    SEL R2, R4, R0
    STORE R2, 10
    SEL R3, R4, R3
    SEL R7, R5, R7

# Attack from the current level. A zero gate overrides every stage.
    PARAM R2, 5
    ADD R2, R6, R2
    LT R2, R5
    SEL R2, R2, R5
    SEL R4, R3, R0
    LT R0, R1
    SEL R4, R4, R0
    STORE R4, 1
    SEL R3, R3, R0
    PARAM R4, 7
    SEL R4, R4, R0
    PARAM R5, 6
    PARAM R1, 8
    SEL R5, R5, R1
    SUB R4, R4, R6
    WSET R4, R5
    WGET R4, 0
    ADD R6, R6, R4
# Silence the last few counts below the rounding floor on release.
    LIT R4, 1024
    LT R6, R4
    SEL R6, R0, R6
    LT R0, R3
    SEL R6, R2, R6
    STORE R6, 2
    ASR R6, R6, 7

# Independent percussive modulator decay with a programmable floor.
    PARAM R1, 9
    WSET R7, R1
    WGET R2, 0
    SUB R7, R7, R2
    STORE R7, 3
    ASR R7, R7, 7
    PARAM R1, 10
    ADD R7, R7, R1
    CLIP R7, R7

# Op 4 feeds 3. Split 3 between op 2 and the carrier phase input.
# Start modulator ratios in phase so an integer cascade has zero mean.
    LOAD R4, 10
    LT R0, R4
    LOAD R1, 7
    SEL R1, R0, R1
    PARAM R2, 3
    ADD R1, R1, R2
    STORE R1, 7
    WAVE R1, R1, 0
    PARAM R2, 11
    MUL R1, R1, R2
    SHL R1, R1, 8
    LOAD R2, 6
    SEL R2, R0, R2
    PARAM R3, 2
    ADD R2, R2, R3
    STORE R2, 6
    ADD R2, R2, R1
    WAVE R2, R2, 0
    MUL R2, R2, R7
    PARAM R1, 12
    MUL R1, R2, R1
    SHL R1, R1, 8
    PARAM R3, 13
    MUL R5, R2, R3
    SHL R5, R5, 8

# Op 2 modulates frequency. P14 is peak deviation in phase units x128.
    LOAD R2, 5
    SEL R2, R0, R2
    PARAM R3, 1
    ADD R2, R2, R3
    STORE R2, 5
    ADD R1, R1, R2
    WAVE R1, R1, 0
    MUL R1, R1, R7
    PARAM R2, 14
    WSET R1, R2
    WGET R1, 0
    LOAD R2, 4
    PARAM R3, 0
    ADD R2, R2, R3
    ADD R2, R2, R1
    STORE R2, 4
    ADD R2, R2, R5
    WAVE R1, R2, 0
    WAVE R2, R2, 1
    SUB R2, R2, R1
    PARAM R3, 15
    MUL R2, R2, R3
    ADD R1, R1, R2

# State variable low pass. Track the dry source even in bypass.
    PARAM R2, 16
    PARAM R3, 17
    MUL R3, R3, R7
    ADD R2, R2, R3
    LOAD R3, 8
    LOAD R4, 9
    MUL R5, R4, R2
    ADD R3, R3, R5
    CLIP R3, R3
    STORE R3, 8
    PARAM R5, 18
    MUL R5, R5, R4
    ADD R5, R5, R3
    SUB R5, R1, R5
    CLIP R5, R5
    MUL R5, R5, R2
    ADD R4, R4, R5
    CLIP R4, R4
    STORE R4, 9
    PARAM R2, 19
    LT R0, R2
    SEL R1, R3, R1
    MUL R1, R1, R6
    PARAM R2, 20
    MUL R2, R1, R2
    LEFT R2
    PARAM R2, 21
    MUL R2, R1, R2
    RIGHT R2
