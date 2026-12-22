/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include "../include/address_limit.h"

#include <aevum_compact.h>

bool snd_buffer(const void *data, uint32_t length, uint32_t alignment)
{
    uint32_t address = (uint32_t)data;
    uint32_t ram = program_limit();

    return address != 0 && (address & (alignment - 1u)) == 0 &&
           address < ram && length <= ram - address;
}

void snd_backend_master(uint32_t left, uint32_t right)
{
    *AEVUM_SOUND_MASTER_VOLUME = left | (right << 8);
}

void snd_backend_filter(uint32_t cutoff, uint32_t resonance, uint32_t mode)
{
    *AEVUM_SOUND_FILTER_CUTOFF = cutoff;
    *AEVUM_SOUND_FILTER_RESONANCE = resonance;
    *AEVUM_SOUND_FILTER_MODE = mode;
}

void snd_backend_quiet(void)
{
    for (uint32_t index = 0; index < SND_CHANNELS; index++) {
        snd_backend_channel_stop(index);
        snd_backend_voice_stop(index);
    }
    if (snd_session.compact) {
        for (uint32_t index = SND_CHANNELS; index < AEVUM_COMPACT_VOICES; index++) {
            snd_backend_channel_stop(index);
        }
    }
    *AEVUM_SOUND_FILTER_MODE = 0;
}

#if !__AEVUM_PROFILE__
void snd_backend_upload(uint32_t address, const uint8_t *data, uint32_t length)
{
    *AEVUM_SOUND_SRAM_ADDR = address;
    while (length >= 4) {
        *AEVUM_SOUND_SRAM_DATA = (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
                                ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
        data += 4;
        length -= 4;
    }
    if (length != 0) {
        uint32_t word = 0;

        for (uint32_t index = 0; index < length; index++) {
            word |= (uint32_t)data[index] << (index * 8u);
        }
        *AEVUM_SOUND_SRAM_DATA = word;
    }
}

#endif

bool snd_backend_channel_playing(uint32_t channel)
{
    return (*AEVUM_CHANNEL_CONTROL(channel) & AEVUM_CHANNEL_PLAY) != 0;
}

uint32_t snd_backend_channel_position(uint32_t channel)
{
    return *AEVUM_CHANNEL_POSITION(channel) - snd_session.origin[channel];
}

void snd_backend_channel_stop(uint32_t channel)
{
    *AEVUM_CHANNEL_CONTROL(channel) = 0;
}

/* The guest passes a byte address and relative sample counts. Both compact
 * register sets take absolute points and an inclusive end. */
static void compact_segment(uint32_t channel, const SndSamplePlay *play, uint32_t address, bool next)
{
    uint32_t width = snd_session.samples[play->sample & 63u].format;
    uint32_t base = address / width;
    uint32_t first = base + (play->loop_length == 0 ? 0 : play->loop_start);
    uint32_t count = play->loop_length == 0 ? play->length : play->loop_length;

    if (next) {
        *AEVUM_COMPACT_NEXT_START(channel) = first;
        *AEVUM_COMPACT_NEXT_END(channel) = first + count - 1u;
        *AEVUM_COMPACT_NEXT_CURRENT(channel) = base;
    } else {
        snd_session.origin[channel] = base;
        *AEVUM_COMPACT_START(channel) = first;
        *AEVUM_COMPACT_END(channel) = first + count - 1u;
        *AEVUM_COMPACT_CURRENT(channel) = base;
    }
}

void snd_backend_channel_segment(uint32_t channel, const SndSamplePlay *play, uint32_t address)
{
    if (snd_session.compact) {
        compact_segment(channel, play, address, false);
        return;
    }
    *AEVUM_CHANNEL_START(channel) = address;
    *AEVUM_CHANNEL_LENGTH(channel) = play->length;
    *AEVUM_CHANNEL_LOOP_START(channel) = play->loop_start;
    *AEVUM_CHANNEL_LOOP_LENGTH(channel) = play->loop_length;
}

void snd_backend_channel_tune(uint32_t channel, uint32_t rate, uint32_t volume, uint32_t pan)
{
    *AEVUM_CHANNEL_RATE(channel) = rate;
    *AEVUM_CHANNEL_VOLUME(channel) = volume;
    *AEVUM_CHANNEL_PAN(channel) = pan;
}

void snd_backend_channel_start(uint32_t channel, uint32_t control)
{
    *AEVUM_CHANNEL_CONTROL(channel) = control | AEVUM_CHANNEL_PLAY;
}

void snd_backend_voice_stop(uint32_t index)
{
    *AEVUM_VOICE_CONTROL(index) = 0;
}

void snd_backend_voice_configure(uint32_t index, const SndVoiceSpec *spec)
{
    *AEVUM_VOICE_FREQ(index) = spec->frequency;
    *AEVUM_VOICE_PULSE_WIDTH(index) = spec->pulse_width;
    *AEVUM_VOICE_ATTACK_DECAY(index) = spec->attack_decay;
    *AEVUM_VOICE_SUSTAIN_RELEASE(index) = spec->sustain_release;
    *AEVUM_VOICE_VOLUME(index) = spec->volume;
    *AEVUM_VOICE_PAN(index) = spec->pan;
    *AEVUM_VOICE_ROUTE(index) = spec->route;
    *AEVUM_VOICE_CONTROL(index) = (*AEVUM_VOICE_CONTROL(index) & AEVUM_VOICE_GATE) | spec->control;
}

void snd_backend_voice_gate(uint32_t index, uint32_t enabled)
{
    uint32_t control = *AEVUM_VOICE_CONTROL(index) & ~AEVUM_VOICE_GATE;

    *AEVUM_VOICE_CONTROL(index) = control | enabled;
}

void snd_backend_voice_modulate(uint32_t index, const SndEffectStep *step)
{
#ifdef __AEVUM__
    if (!snd_session.compact && program_limit() == 0xF0000000u) {
        DriverRequest(DRIVER_SOUND, SOUND_REQUEST_STEP, index, step->frequency, step->volume | (step->gate << 8));
        return;
    }
#endif
    *AEVUM_VOICE_FREQ(index) = step->frequency;
    *AEVUM_VOICE_VOLUME(index) = step->volume;
    snd_backend_voice_gate(index, step->gate);
}

bool snd_backend_voice_active(uint32_t index)
{
    return (*AEVUM_VOICE_CONTROL(index) & AEVUM_VOICE_GATE) != 0 || *AEVUM_VOICE_ENV(index) != 0;
}

void snd_backend_voice_inspect(uint32_t index, SndVoiceState *out)
{
    out->envelope = *AEVUM_VOICE_ENV(index);
    out->oscillator = *AEVUM_VOICE_OSC(index);
}

bool snd_backend_channel_format(uint32_t channel, uint32_t control)
{
    return ((*AEVUM_CHANNEL_CONTROL(channel) ^ control) & AEVUM_CHANNEL_16_BIT) == 0;
}

void snd_backend_channel_stage(uint32_t channel, const SndSamplePlay *play, uint32_t address)
{
    uint32_t rate = *AEVUM_CHANNEL_RATE(channel);

    /* Freeze progression while the scalar writes replace the pending set. */
    *AEVUM_CHANNEL_RATE(channel) = 0;
    if (!snd_session.compact) {
        snd_backend_channel_segment(channel, play, address);
    } else if (snd_backend_channel_playing(channel)) {
        *AEVUM_COMPACT_SWAP(channel) = AEVUM_COMPACT_DISARM;
        if (play->length == 0) {
            *AEVUM_COMPACT_SWAP(channel) = AEVUM_COMPACT_SWAP_SILENCE;
        } else {
            compact_segment(channel, play, address, true);
            *AEVUM_COMPACT_SWAP(channel) = play->loop_length == 0 ?
                AEVUM_COMPACT_SWAP_ONCE : AEVUM_COMPACT_SWAP_LOOP;
        }
    }
    *AEVUM_CHANNEL_RATE(channel) = rate;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
