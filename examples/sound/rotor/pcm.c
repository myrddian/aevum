// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "rotor.h"

/* LIBSND allocates eight channels. This player holds its sound claim and
 * drives all twelve voices and the whole sample store itself. */
#define PORT(address) ((uint32_t)(address))
#define PLAIN (AEVUM_CHANNEL_PLAY | AEVUM_CHANNEL_16_BIT | AEVUM_COMPACT_INTERPOLATE)

static uint32_t extent[SAMPLES * 2];
static uint32_t rates[AEVUM_COMPACT_VOICES];
static int slides[AEVUM_COMPACT_VOICES], sliding[AEVUM_COMPACT_VOICES];

AevumDeviceStatus pcm_load(const char *bank)
{
    return port_load(bank, extent);
}

/* Stop, point at the sample, then set the sound and play: three traps. */
static void start(uint32_t voice, uint32_t sample, uint32_t lead_in, uint32_t rate, uint32_t volume,
                  uint32_t pan, uint32_t mode)
{
    static uint32_t span[3], sound[4];

    span[0] = extent[sample * 2];
    span[1] = extent[sample * 2 + 1];
    span[2] = span[0] + lead_in;
    sound[0] = rate;
    sound[1] = volume;
    sound[2] = pan;
    sound[3] = mode;
    rates[voice] = rate;
    sliding[voice] = 0;
    port_write(PORT(AEVUM_COMPACT_CONTROL(voice)), 0);
    port_burst(PORT(AEVUM_COMPACT_START(voice)), span, 3);
    port_burst(PORT(AEVUM_COMPACT_RATE(voice)), sound, 4);
}

void pcm_hit(uint32_t voice, uint32_t sample, uint32_t rate, uint32_t volume, uint32_t pan)
{
    start(voice, sample, 0, rate, volume, pan, PLAIN);
}

/* Pitched samples are recorded at C4, MIDI 60. */
static uint32_t pitched_rate(int midi)
{
    return increment(midi) * 1024u / (increment(60) >> 5);
}

void pcm_note(uint32_t voice, uint32_t sample, int midi, uint32_t volume, uint32_t pan)
{
    start(voice, sample, 0, pitched_rate(midi), volume, pan, PLAIN);
}

/* The driven layer sits on the synth bass, through the resonant filter. The
 * filter feeds both sides at full level, so this plays 6 dB above a centred voice. */
void pcm_bass(int midi, uint32_t volume)
{
    start(V_BASS, DRIVE, 0, pitched_rate(midi), volume, 128, PLAIN | AEVUM_CHANNEL_FILTER);
}

/* A silent loop. pcm_shape brings it in. */
void pcm_loop(uint32_t voice, uint32_t sample, uint32_t lead_in, uint32_t mode)
{
    start(voice, sample, lead_in, NATURAL_RATE, 0, 128, PLAIN | AEVUM_COMPACT_LOOP | mode);
}

void pcm_shape(uint32_t voice, uint32_t rate, uint32_t volume, uint32_t pan)
{
    static uint32_t sound[3];

    sound[0] = rate;
    sound[1] = volume;
    sound[2] = pan;
    port_burst(PORT(AEVUM_COMPACT_RATE(voice)), sound, 3);
}

/* The voice's own volume ramp: one unit every divider + 1 samples. */
void pcm_swell(uint32_t voice, uint32_t from, uint32_t to, uint32_t frames)
{
    static uint32_t ramp[2];
    bool down = from > to;
    uint32_t low = down ? to : from, high = down ? from : to;
    uint32_t divider = frames / (high - low);

    divider = divider > 256 ? 256 : divider < 1 ? 1 : divider;
    ramp[0] = low | high << 8 | 1u << 16 | (divider - 1) << 24;
    ramp[1] = AEVUM_COMPACT_RAMP_ENABLE | (down ? AEVUM_COMPACT_RAMP_DOWN : 0);
    port_burst(PORT(AEVUM_COMPACT_RAMP(voice)), ramp, 2);
}

/* Bend a voice by delta in 1/1024 of its rate every tick. */
void pcm_slide(uint32_t voice, int delta, int ticks)
{
    slides[voice] = delta;
    sliding[voice] = ticks;
}

void pcm_tick(void)
{
    for (uint32_t voice = 0; voice < AEVUM_COMPACT_VOICES; voice++) {
        if (sliding[voice]) {
            sliding[voice]--;
            rates[voice] += (int)rates[voice] * slides[voice] / 1024;
            port_write(PORT(AEVUM_COMPACT_RATE(voice)), rates[voice]);
        }
    }
}

void pcm_stop(uint32_t voice)
{
    sliding[voice] = 0;
    port_write(PORT(AEVUM_COMPACT_CONTROL(voice)), 0);
}

void pcm_quiet(void)
{
    for (uint32_t voice = 0; voice < AEVUM_COMPACT_VOICES; voice++) {
        pcm_stop(voice);
    }
}
