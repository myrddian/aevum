// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef ROTOR_H
#define ROTOR_H

#include <aevum.h>
#include <aevum_compact.h>
#include <aevum_dsp.h>
#include <aevum_snd.h>
#include <kernel.h>
#include <stdbool.h>
#include <string.h>

#define TRY(call) do { AevumDeviceStatus err = (call); if (err) return err; } while (0)
#include "patch.h"

#define STEP 4410u /* one sixteenth at 150 BPM, in 44.1 kHz frames */
#define BARS 60
#define LAST_HIT (BARS - 2)
#define TICK (STEP / 2) /* how often moving PCM voices are updated */
#define NATURAL_RATE 0x8000 /* the samples run at 22,050 Hz */

/* Samples, in the order samples.py writes them. */
enum { KICK, SNARE, HAT, OPEN_HAT, TOM, CRASH, ROTOR, BRASS, PLUCK, DRIVE, BOOM, REVERSE, RISER,
       SAMPLES };
/* The twelve PCM voices. A closed hat chokes the open one, so they share. The left tom's
 * voice also plays the boom, and the crash's the reversed crash and the riser. */
enum {
    V_KICK, V_SNARE, V_HAT, V_BASS, V_TOM_LEFT, V_TOM_RIGHT, V_ROTOR_LEFT, V_ROTOR_RIGHT,
    V_CRASH, V_BRASS_LEFT, V_BRASS_RIGHT, V_PLUCK
};
/* The eight synth voices: bass, three strings, a lead and its double, harmony, arpeggio. */
enum { S_BASS, S_STRINGS, S_LEAD = 4, S_HARMONY = 6, S_ARP = 7, S_VOICES };
enum { T_BASS, T_STRINGS, T_LEAD, T_ARP, T_BELL };
enum { INTRO, GROOVE, THEME, BREAK, REPRISE, SECOND, BUILD, LIFT, FINALE, CODA, PARTS };

/* One register, or several neighbours in a single trap. The words must be static. */
void port_write(uint32_t port, uint32_t value);
void port_burst(uint32_t port, const uint32_t *words, uint32_t count);
AevumDeviceStatus port_load(const char *bank, uint32_t *directory);

AevumDeviceStatus pcm_load(const char *bank);
void pcm_hit(uint32_t voice, uint32_t sample, uint32_t rate, uint32_t volume, uint32_t pan);
void pcm_note(uint32_t voice, uint32_t sample, int midi, uint32_t volume, uint32_t pan);
void pcm_bass(int midi, uint32_t volume);
void pcm_loop(uint32_t voice, uint32_t sample, uint32_t lead_in, uint32_t mode);
void pcm_shape(uint32_t voice, uint32_t rate, uint32_t volume, uint32_t pan);
void pcm_swell(uint32_t voice, uint32_t from, uint32_t to, uint32_t frames);
void pcm_slide(uint32_t voice, int delta, int ticks);
void pcm_tick(void);
void pcm_stop(uint32_t voice);
void pcm_quiet(void);
void flight_tick(int tick);

uint32_t increment(int midi);
AevumDeviceStatus synth_start(void);
AevumDeviceStatus synth_beat(void);
AevumDeviceStatus synth_note(int voice, int tone, int midi, int velocity, uint32_t end);
AevumDeviceStatus synth_mood(int part);
AevumDeviceStatus synth_sweep(int cutoff);
AevumDeviceStatus synth_expire(uint32_t now);

int section(int bar);
AevumDeviceStatus score_step(int step, uint32_t when);

#endif
