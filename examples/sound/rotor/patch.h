// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef ROTOR_PATCH_H
#define ROTOR_PATCH_H

/* The parameter layout of ROTOR.DSP. patch.py reads both lists from here, so
 * keep one plain name for each number, in capitals. */

#define PATCH_ID 0x524f5401u

/* Words 0 to 27 of each voice. */
enum {
    PITCH, SERIAL, LEVEL, SLEW, SUSTAIN, PUNCH, GLIDE, FALL,
    RATIO_B, RATIO_SUB, RATIO_C, SWEEP, BEND, MIX_A, MIX_B, MIX_C, MIX_SUB,
    CUTOFF, CONTOUR, DAMPING, GRIT, VIBRATO, PUMP, LEFT, RIGHT, VOICE_PARAMS
};

/* Shared by the control and effect streams. */
enum {
    VIBRATO_RATE, PHASER_RATE, PHASER_DEPTH, PHASER_CENTRE, BEAT_RATE, DUCK, BLADES, SWEEP_TO,
    DRIFT_RATE, PHASER, ECHO, ECHO_FEEDBACK, ROOM, ROOM_DECAY, SQUEEZE, MASTER, GLOBALS
};

/* Global n sits in the last four words of voice n / 4. */
#define GLOBAL(n) ((n) / 4 * 32 + 28 + (n) % 4)

#endif
