// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gravitas.h"
#include <cons32_snd.h>

static uint32_t voices[3], last;
static bool live, quiet;

void music_init(void)
{
    if (snd_init()) {
        return;
    }
    for (uint32_t i = 0; i < 3; i++) {
        if (snd_voice_reserve(i, &voices[i])) {
            snd_shutdown();
            return;
        }
    }
    live = true;
    last = 0xffffffffu;
}

/* Keep the chord moving without reading the resident velocities back.
 * The CPU comparison can use the measured kinetic energy directly. */
void music_update(void)
{
    static const uint32_t root[SCENES] = {55, 73, 65, 49, 82};
    static const uint32_t melody[8] = {8, 10, 12, 9, 8, 12, 15, 12};
    if (!live) {
        return;
    }
    bool silence = sim.paused || sim.mute;
    uint32_t beat = (TimeMs() / 940) & 7;
    uint32_t level = sim.energy > 3072 ? 6 : sim.energy / 512;
    if (!sim.scalar) {
        level = (sim.tick / 12 + sim.scene) % 7;
    }
    uint32_t change = sim.scene * 128 + beat * 8 + level;
    if (quiet == silence && (quiet || change == last)) {
        return;
    }
    quiet = silence;
    last = change;
    for (uint32_t i = 0; i < 3; i++) {
        if (quiet) {
            snd_voice_gate(voices[i], 0);
            continue;
        }
        uint32_t hz = root[sim.scene];
        if (i == 1) {
            hz = hz * 3 / 2 + 1;
        } else if (i == 2) {
            hz = hz * melody[beat] / (level > 3 ? 2 : 4);
        }
        SndVoiceSpec spec = {0, 1024, SND_VOICE_TRIANGLE, 0x98, 0x99, 52, 128, 0};
        spec.pan = 48 + 80 * i;
        if (i == 2) {
            spec.volume = 12 + 5 * level;
        }
        if (!snd_voice_freq_hz(hz, &spec.frequency) && !snd_voice_configure(voices[i], &spec)) {
            snd_voice_gate(voices[i], 1);
        }
    }
}

void music_stop(void)
{
    if (live) {
        snd_shutdown();
    }
}
