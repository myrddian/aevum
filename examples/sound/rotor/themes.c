// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "themes.h"

/* Bass, then three string notes. The final themes sound two semitones higher. */
const int chords[CHORDS][4] = {
    {31, 55, 58, 62}, {29, 53, 57, 60}, {39, 55, 58, 63}, {38, 54, 57, 62},
    {34, 53, 58, 62}, {36, 55, 60, 63}, {38, 53, 57, 62}, {40, 56, 59, 64},
};

const int harmony[BARS] = {
    Gm, Gm, Gm, Gm, Gm, Gm, Eb, F, Gm, F, Eb, D, Gm, Bb, Cm, D,
    Eb, F, Gm, D, Gm, F, Eb, D, Gm, Bb, Cm, D,
    Eb, F, Dm, Gm, Cm, F, Bb, D, Eb, F, E, E,
    Gm, F, Eb, D, Gm, Bb, Cm, D, Eb, F, Dm, Gm, Cm, F, Bb, D,
    Eb, F, Gm, Gm,
};

/* The first theme falls in groups of three. */
static const Event first[8][EVENTS] = {
    {{0, 79, 74, 3}, {3, 77, 74, 3}, {6, 74, 70, 4}, {10, 70, 67, 2}, {12, 72, 69, 4}},
    {{0, 72, 69, 3}, {3, 69, 65, 3}, {6, 77, 72, 8}, {14, 76, 72, 2}, {0, 0, 0, 0}},
    {{0, 75, 70, 3}, {3, 74, 70, 3}, {6, 70, 67, 4}, {10, 69, 65, 2}, {12, 67, 63, 4}},
    {{0, 69, 66, 6}, {6, 74, 69, 4}, {10, 78, 74, 6}, {0, 0, 0, 0}, {0, 0, 0, 0}},
    {{0, 79, 74, 3}, {3, 82, 79, 3}, {6, 81, 77, 4}, {10, 79, 74, 2}, {12, 74, 70, 4}},
    {{0, 77, 74, 3}, {3, 74, 70, 3}, {6, 82, 77, 10}, {0, 0, 0, 0}, {0, 0, 0, 0}},
    {{0, 84, 79, 4}, {4, 82, 79, 2}, {6, 79, 75, 4}, {10, 75, 72, 2}, {12, 72, 67, 4}},
    {{0, 74, 69, 6}, {6, 78, 74, 4}, {10, 81, 78, 6}, {0, 0, 0, 0}, {0, 0, 0, 0}},
};

/* The second enters off the beat, holds its notes and climbs to the high B flat. */
static const Event second[8][EVENTS] = {
    {{2, 70, 67, 2}, {4, 75, 70, 6}, {10, 74, 70, 6}, {0, 0, 0, 0}, {0, 0, 0, 0}},
    {{0, 72, 69, 6}, {6, 69, 65, 2}, {8, 77, 72, 8}, {0, 0, 0, 0}, {0, 0, 0, 0}},
    {{2, 69, 65, 2}, {4, 74, 69, 6}, {10, 72, 69, 6}, {0, 0, 0, 0}, {0, 0, 0, 0}},
    {{0, 70, 67, 6}, {6, 67, 62, 2}, {8, 74, 70, 8}, {0, 0, 0, 0}, {0, 0, 0, 0}},
    {{2, 72, 67, 2}, {4, 79, 75, 6}, {10, 77, 72, 3}, {13, 75, 72, 3}, {0, 0, 0, 0}},
    {{0, 77, 72, 8}, {8, 81, 77, 8}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}},
    {{0, 82, 77, 6}, {6, 81, 77, 3}, {9, 77, 74, 3}, {12, 74, 70, 4}, {0, 0, 0, 0}},
    {{0, 78, 74, 10}, {10, 74, 69, 3}, {13, 72, 69, 3}, {0, 0, 0, 0}, {0, 0, 0, 0}},
};

const Event *theme_bar(int part, int bar)
{
    switch (part) {
    case THEME:
        return first[bar - 8];
    case REPRISE:
        return first[bar - 20];
    case SECOND:
        return second[bar - 28];
    case LIFT:
        return first[bar - 40];
    case FINALE:
        return second[bar - 48];
    default:
        return 0;
    }
}
