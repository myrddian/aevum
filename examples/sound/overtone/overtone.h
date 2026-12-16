// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef OVERTONE_H
#define OVERTONE_H

#include <cons32.h>
#include <cons32_gfxcore.h>
#include <cons32_snd.h>
#include <cons32_dsp.h>
#include <kernel.h>
#include <stdbool.h>

#define TRY(call) do { Cons32DeviceStatus err = (call); if (err) return err; } while (0)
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
Cons32DeviceStatus panel_init(void);
Cons32DeviceStatus present(void);
Cons32DeviceStatus sound_start(void);
Cons32DeviceStatus update(void);
Cons32DeviceStatus control(int ch);
Cons32DeviceStatus key_up(int key);

#endif
