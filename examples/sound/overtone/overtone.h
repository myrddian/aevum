// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef OVERTONE_H
#define OVERTONE_H

#include <aevum.h>
#include <aevum_gfxcore.h>
#include <aevum_snd.h>
#include <aevum_dsp.h>
#include <kernel.h>
#include <stdbool.h>

#define TRY(call) do { AevumDeviceStatus err = (call); if (err) return err; } while (0)
#define STEP 6615u
enum { ATTACK, DECAY, SUSTAIN, RELEASE, INDEX, CUTOFF, DELAY, ROOM, KNOBS };
enum { FM_OFF = 1, LP_OFF = 2, ECHO_OFF = 4, ROOM_OFF = 8 };
typedef struct {
    int preset, knob, bypass, step;
    int level[KNOBS];
    bool auto_play, running;
    int note[8];
} Instrument;

extern Instrument synth;
extern CoreContext ctx;
extern const int melody[4][16];
extern const int bass[16];
AevumDeviceStatus panel_init(void);
AevumDeviceStatus present(void);
AevumDeviceStatus sound_start(void);
AevumDeviceStatus update(void);
AevumDeviceStatus control(int ch);
AevumDeviceStatus key_up(int key);

#endif
