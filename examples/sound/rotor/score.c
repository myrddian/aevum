// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "themes.h"

/* Night Rotor: an original piece in G minor that ends a tone higher. Every
 * pattern is a bar of sixteenths. Bit i of a drum or brass mask is step i. */

/* One bar's setting, shared by every instrument. */
typedef struct {
    int number, part, step;
    int chord[4];
} Bar;

int section(int bar)
{
    static const uint8_t parts[BARS / 4] = {
        INTRO, GROOVE, THEME, THEME, BREAK, REPRISE, REPRISE, SECOND, SECOND, BUILD,
        LIFT, LIFT, FINALE, FINALE, CODA
    };
    return parts[bar / 4];
}

static bool on(uint32_t mask, int i)
{
    return (mask >> i) & 1;
}

static bool last_bar(const Bar *bar)
{
    return bar->number < LAST_HIT && section(bar->number + 1) != bar->part;
}

/* Toms answer left and right over the last half bar before a new part. Each drops in pitch. */
static bool fill(const Bar *bar)
{
    static const int notes[8] = {67, 67, 64, 62, 60, 60, 57, 55};
    int i = bar->step, voice = i & 1 ? V_TOM_RIGHT : V_TOM_LEFT;

    if (i < 8 || !last_bar(bar)) {
        return false;
    }
    pcm_note(voice, TOM, notes[i - 8], 125 + (i - 8) * 8, i & 1 ? 215 : 40);
    pcm_slide(voice, -45, 3);
    return true;
}

/* No two neighbouring hats share a pitch, level and place. */
static void hats(const Bar *bar)
{
    static const uint8_t level[16] = {84, 32, 56, 38, 90, 30, 64, 36, 82, 34, 58, 42, 92, 32, 0, 0};
    int i = bar->step;

    if (i == 14) {
        pcm_hit(V_HAT, OPEN_HAT, NATURAL_RATE, 80, 170);
    } else if (i != 15) {
        int spread = (bar->number * 5 + i * 7) & 15;
        pcm_hit(V_HAT, HAT, NATURAL_RATE - 900 + spread * 120, level[i], 118 + spread * 5);
    }
}

/* A new part lands on a crash and a sub drop. A reversed crash leads into it. */
static void landmarks(const Bar *bar)
{
    int i = bar->step, number = bar->number;
    bool first = number == LAST_HIT || (number > 0 && section(number - 1) != bar->part);

    if (i == 0 && bar->part != INTRO && (number % 4 == 0 || number == LAST_HIT)) {
        pcm_hit(V_CRASH, CRASH, first ? NATURAL_RATE : NATURAL_RATE + 2600, first ? 115 : 70,
                number & 4 ? 90 : 165);
    }
    if (i == 0 && first) {
        pcm_hit(V_TOM_LEFT, BOOM, NATURAL_RATE, 210, 128);
    }
    if (i == 5 && last_bar(bar) && bar->part != BUILD) {
        pcm_hit(V_CRASH, REVERSE, NATURAL_RATE, 0, 128);
        pcm_swell(V_CRASH, 10, 120, 10 * STEP);
    }
}

static void kick(int volume)
{
    pcm_hit(V_KICK, KICK, NATURAL_RATE, volume, 128);
}

static void snare(int rate, int volume, int pan)
{
    pcm_hit(V_SNARE, SNARE, NATURAL_RATE + rate, volume, pan);
}

static void drums(const Bar *bar)
{
    int i = bar->step, number = bar->number, part = bar->part;

    landmarks(bar);
    if (number >= LAST_HIT) {
        if (number == LAST_HIT && i == 0) {
            kick(225);
        }
        return;
    }
    if (number >= 2 && part != BREAK) {
        hats(bar);
    }
    if (part == BUILD && number >= 38) {
        int rise = (number - 38) * 16 + i;
        if (rise >= 16 || !(i & 1)) {
            snare(rise * 260, 45 + rise * 4, 122 + (i & 1 ? 30 : -30));
        }
    }
    if (fill(bar) || number < 2) {
        return;
    }
    if (part == INTRO || part == BREAK || part == BUILD) {
        if (i == 0 || i == 8 || (part == BUILD && !(i & 3))) {
            kick(185);
        }
        return;
    }
    if (on(number & 1 ? 0x0549 : 0x0509, i)) {
        kick(i ? 195 : 220);
    }
    if (i == 4 || i == 12) {
        snare(i == 4 ? 0 : -700, 190, 122);
    } else if (on(number & 1 ? 0xA280 : 0x0280, i)) {
        snare(2600, 34, 96); /* ghost notes */
    }
}

/* Two voices, a chord tone each. Held stabs swell in hardware and every other bar falls away. */
static void brass(const Bar *bar)
{
    static const uint32_t stabs[PARTS] = {
        0, 0x0049, 0x1000, 0, 0x1040, 0x0401, 0, 0x1040, 0x0449, 0x0049
    };
    int i = bar->step, part = bar->part;
    uint32_t mask = part == GROOVE && (bar->number & 1) ? 0x4400 : stabs[part];

    if (bar->number < LAST_HIT ? !on(mask, i) : bar->number != LAST_HIT || i) {
        return;
    }
    for (int side = 0; side < 2; side++) {
        uint32_t voice = V_BRASS_LEFT + side;
        pcm_note(voice, BRASS, bar->chord[2 + side], 104, side ? 200 : 55);
        if (i == 12) {
            pcm_swell(voice, 40, 150, 3 * STEP);
        } else if ((bar->number & 1) && i >= 6) {
            pcm_slide(voice, side ? -17 : -21, 7);
        }
    }
}

/* Plucks circle the listener against the beat. */
static void pluck(const Bar *bar)
{
    int i = bar->step, part = bar->part;

    if (part != INTRO && part != GROOVE && part != THEME && part != CODA && on(0xB6DA, i)) {
        int turn = (i * 5) & 15;
        int pan = 20 + (turn < 8 ? turn : 15 - turn) * 30;
        pcm_note(V_PLUCK, PLUCK, bar->chord[1 + i % 3] + 12,
                 (part == BREAK ? 100 : 70) + (i & 3 ? 0 : 16), pan);
    }
}

/* Straight sixteenths with octave accents: semitones above the root. The
 * filter opens with the piece and snaps up on each accent. */
static AevumDeviceStatus bass(const Bar *bar, uint32_t when)
{
    static const uint8_t gallop[16] = {0, 0, 12, 0, 0, 12, 0, 7, 0, 0, 12, 0, 12, 0, 7, 12};
    static const uint8_t drive[16] = {0, 12, 0, 0, 12, 0, 0, 12, 0, 0, 12, 0, 7, 7, 12, 12};
    static const uint16_t open[PARTS] = {260, 420, 520, 220, 600, 560, 300, 740, 800, 700};
    int i = bar->step, part = bar->part;

    if (bar->number < 2 || bar->number > LAST_HIT || (bar->number == LAST_HIT && i)) {
        return AEVUM_DEVICE_OK;
    }
    if (part == BREAK || bar->number == LAST_HIT) {
        return i & 7 ? AEVUM_DEVICE_OK :
               synth_note(S_BASS, T_BASS, bar->chord[0], 110, when + 7 * STEP);
    }
    int jump = part == BUILD ? 0 : part == SECOND || part == FINALE ? drive[i] : gallop[i];
    int note = bar->chord[0] + jump;
    int cutoff = open[part] + (jump == 12 ? 260 : 0);
    if (part == BUILD) {
        cutoff += ((bar->number - 36) * 16 + i) * 9;
    }
    TRY(snd_set_filter(cutoff, 9, SND_FILTER_LOW));
    pcm_bass(note + 24, i & 3 ? 34 : 46);
    return synth_note(S_BASS, T_BASS, note, i & 3 ? 104 : 128, when + 3300);
}

/* The lead slides between notes on its own voice. A second sounds an octave away:
 * below at first, then above for the finale. */
static AevumDeviceStatus lead(const Bar *bar, int note, uint32_t end)
{
    bool high = bar->part == LIFT || bar->part == FINALE;

    TRY(synth_note(S_LEAD, T_LEAD, note, 122, end));
    return synth_note(S_LEAD + 1, T_LEAD, high ? note + 12 : note - 12, high ? 56 : 84, end);
}

static AevumDeviceStatus melody(const Bar *bar, int key, uint32_t when)
{
    static const int order[4] = {3, 1, 2, 3};
    int i = bar->step, part = bar->part;

    /* Bells stay off the main lead voice, which is then ready for the theme. */
    if (part == BREAK && (i & 3) == 0) {
        int note = bar->chord[order[i >> 2]] + (i == 12 ? 24 : 12);
        return synth_note(S_LEAD + 1 + ((i >> 2) & 1), T_BELL, note, 116, when + 7 * STEP);
    }
    if (bar->number == LAST_HIT && i == 0) {
        TRY(lead(bar, 79 + key, when + 14 * STEP));
        return synth_note(S_HARMONY, T_LEAD, 74 + key, 90, when + 14 * STEP);
    }
    const Event *event = theme_bar(part, bar->number);
    for (int n = 0; event && n < EVENTS; n++) {
        if (event[n].length && event[n].step == i) {
            uint32_t end = when + event[n].length * STEP - 300;
            TRY(lead(bar, event[n].lead + key, end));
            if (part != THEME && part != SECOND) {
                TRY(synth_note(S_HARMONY, T_LEAD, event[n].harmony + key, 88, end));
            }
        }
    }
    return AEVUM_DEVICE_OK;
}

static AevumDeviceStatus accompany(const Bar *bar, uint32_t when)
{
    static const int shape[8] = {1, 2, 3, 2, 1, 3, 2, 3};
    int i = bar->step;

    if (i == 0 && bar->number != BARS - 1) {
        for (int n = 0; n < 3; n++) {
            TRY(synth_note(S_STRINGS + n, T_STRINGS, bar->chord[n + 1], 112, when + 15 * STEP));
        }
    }
    if (bar->part == INTRO || bar->number >= LAST_HIT) {
        return AEVUM_DEVICE_OK;
    }
    /* Under a melody the arpeggio keeps to the offbeats. */
    if (theme_bar(bar->part, bar->number) == 0 || (i & 1)) {
        int note = bar->chord[shape[i & 7]] + (i & 4 ? 24 : 12);
        return synth_note(S_ARP, T_ARP, note, i & 3 ? 96 : 120, when + 3000);
    }
    return AEVUM_DEVICE_OK;
}

/* Set the part's room and rhythm on its first beat. The build opens every filter. */
static AevumDeviceStatus mood(const Bar *bar)
{
    if (bar->part == BUILD) {
        int climb = (bar->number - 36) * 16 + bar->step;
        if (climb) {
            return synth_sweep(climb * 95);
        }
    }
    if (bar->step == 0 && (bar->number == 0 || section(bar->number - 1) != bar->part)) {
        return synth_mood(bar->part);
    }
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus score_step(int step, uint32_t when)
{
    Bar bar;
    int key = step >= 40 * 16 ? 2 : 0;

    bar.number = step / 16;
    bar.step = step & 15;
    bar.part = section(bar.number);
    for (int n = 0; n < 4; n++) {
        bar.chord[n] = chords[harmony[bar.number]][n] + key;
    }
    drums(&bar);
    TRY(bass(&bar, when));
    TRY(melody(&bar, key, when));
    brass(&bar);
    pluck(&bar);
    TRY(accompany(&bar, when));
    return mood(&bar);
}
