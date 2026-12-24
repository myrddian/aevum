// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef ROTOR_THEMES_H
#define ROTOR_THEMES_H

#include "rotor.h"

#define EVENTS 5
enum { Gm, F, Eb, D, Bb, Cm, Dm, E, CHORDS };

/* Step and length in sixteenths, lead and harmony as MIDI notes. */
typedef struct {
    int step, lead, harmony, length;
} Event;

extern const int chords[CHORDS][4];
extern const int harmony[BARS];

/* The melody of a bar, or 0 for a part without one. */
const Event *theme_bar(int part, int bar);

#endif
