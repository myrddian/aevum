# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# A saw with one stereo echo at 250 ms. The initial gain is shared.
.version 2
.patch 0x45434802
.voices 4
.param 0, 167391
.param 1, 8192

.voice
    LOAD    R1, 0
    PARAM   R2, 0
    ADD     R1, R1, R2
    STORE   R1, 0
    ASR     R2, R1, 8
    CONTROL R3, 0
    MUL     R2, R2, R3
    LEFT    R2
    RIGHT   R2

# Each group of four instructions visits lanes 0, 1, 2 and 3.
.control
    PARAM R1, 1
    NOP
    NOP
    NOP
    STORE R1, 0
    NOP
    NOP
    NOP

.fx
    INPUT  R1, 0
    INPUT  R1, 1
    NOP
    NOP
    CLIP   R1, R1
    CLIP   R1, R1
    NOP
    NOP
    DWRITE R1, 0
    DWRITE R1, 1
    NOP
    NOP
    DREAD  R2, 10718
    DREAD  R2, 10719
    NOP
    NOP
    ASR    R2, R2, 1
    ASR    R2, R2, 1
    NOP
    NOP
    ADD    R1, R1, R2
    ADD    R1, R1, R2
    NOP
    NOP
    CLIP   R1, R1
    CLIP   R1, R1
    NOP
    NOP
    LEFT   R1
    RIGHT  R1
    NOP
    NOP
