// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef BAY_H
#define BAY_H
#include <aevum.h>
#include <aevum_gfxcore.h>
#include <aevum_snd.h>
#include <aevum_dsp.h>
#include <kernel.h>
#include <stdbool.h>
#include <string.h>

#define TRY(call) do { AevumDeviceStatus err = (call); if (err) return err; } while (0)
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
AevumDeviceStatus sample_upload(void);

int compile(void);
void seal(void);
AevumDeviceStatus generate(void);
AevumDeviceStatus prepare(void);
AevumDeviceStatus install(void);
AevumDeviceStatus adjust(void);
AevumDeviceStatus tick(void);
AevumDeviceStatus transport(void);
AevumDeviceStatus manual(int key, bool down);
AevumDeviceStatus panel_open(void);
AevumDeviceStatus present(void);
#endif
