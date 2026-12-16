// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef BAY_H
#define BAY_H
#include <cons32.h>
#include <cons32_gfxcore.h>
#include <cons32_snd.h>
#include <cons32_dsp.h>
#include <kernel.h>
#include <stdbool.h>
#include <string.h>

#define TRY(call) do { Cons32DeviceStatus err = (call); if (err) return err; } while (0)
enum { A, B, LFO, ENV, MIX, RING, FOLD, LOW, SOURCES };
enum { MOD_A, MOD_B, MIX_X, MIX_Y, RING_X, RING_Y, DRIVE, SIGNAL, CUTOFF_CV, OUTPUT, PORTS };
enum { DEPTH, RATIO, SPEED, COLOR, RESO, RELEASE, SPACE, WARP, KNOBS };
enum { MATRIX, WAVEFORM, DIALS };
enum { LIVE, EDIT, LOOP, UNWIRED, FULL, BUILD };
enum { VOICES = 8, NO_SRC = 8, POINTS = 16 };

typedef struct {
    int port[PORTS], knob[KNOBS], point[POINTS], preset;
} Patch;
typedef struct {
    int mode, row, col, point, knob, status, step, cost, spare;
    bool playing, rhythm, mouse, dragging;
    int x, y;
    int notes[VOICES];
} Interface;
extern Patch patch, active;
extern Interface ui;
extern CoreContext ctx;
extern uint32_t image[SND_DSP_V2_BYTES / 4];
extern uint8_t sine[512];
extern uint32_t pluck;
Cons32DeviceStatus sample_upload(void);

int compile(void);
void seal(void);
Cons32DeviceStatus generate(void);
Cons32DeviceStatus prepare(void);
Cons32DeviceStatus install(void);
Cons32DeviceStatus adjust(void);
Cons32DeviceStatus tick(void);
Cons32DeviceStatus transport(void);
Cons32DeviceStatus manual(int key, bool down);
Cons32DeviceStatus panel_open(void);
Cons32DeviceStatus present(void);
#endif
