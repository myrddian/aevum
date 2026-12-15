# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# 440 Hz saw. Parameter 0 is the unsigned phase step, 1 the Q1.15 gain.
# Only the first voice has a nonzero gain.
.version 1
.patch 0x544f4e01
.voices 4
.param 0, 167391
.param 1, 8192

.voice
    LOAD  R1, 0
    PARAM R2, 0
    ADD   R1, R1, R2
    STORE R1, 0
    ASR   R2, R1, 8
    PARAM R3, 1
    MUL   R2, R2, R3
    LEFT  R2
    RIGHT R2
