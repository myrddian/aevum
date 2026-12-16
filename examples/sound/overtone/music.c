// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "overtone.h"

Instrument synth;
static uint32_t patch[SND_DSP_V2_BYTES / 4];
static uint32_t next_step, serial, ending[8];
static int pitch[8], live, lead;
static bool toured;

typedef struct {
    int knobs[KNOBS];
    int ratio2, ratio3, ratio4; /* hundredths */
    int decay, floor, cascade, split, parallel, deviation;
    int blend, sweep, damping;
} Tone;

/* Glass, tines, reed, bloom, alloy, wire, then accompaniment bass and strings.
 * The four operators exchange both phase and frequency modulation. */
static const Tone tones[8] = {
    {{1, 6, 2, 7, 12, 8, 7, 10}, 200, 350, 500, 620, 700, 9100, 7000, 18400, 27, 1100, 9300, 25700},
    {{1, 8, 5, 6, 9, 5, 4, 7}, 100, 700, 100, 960, 1700, 1800, 5100, 14200, 38, 6200, 7800, 29900},
    {{3, 5, 9, 4, 11, 4, 5, 5}, 200, 100, 300, 1130, 10600, 7300, 20200, 8600, 45, 29000, 10000, 19900},
    {{6, 9, 12, 11, 8, 6, 6, 12}, 101, 199, 301, 355, 8100, 12600, 9200, 11600, 21, 19400, 5100, 28600},
    {{1, 5, 1, 8, 13, 10, 8, 8}, 141, 263, 574, 740, 900, 17300, 12300, 22300, 31, 1300, 7600, 23000},
    {{1, 4, 3, 5, 14, 3, 9, 6}, 50, 200, 400, 1300, 4800, 8500, 20300, 19100, 50, 32000, 11600, 15500},
    {{1, 5, 10, 3, 8, 1, 0, 0}, 100, 200, 300, 1080, 3500, 3300, 7300, 6500, 31, 30000, 4600, 30300},
    {{8, 9, 11, 10, 6, 3, 0, 0}, 201, 99, 300, 415, 3400, 3300, 2500, 6100, 13, 24300, 2100, 30400},
};

static uint32_t increment(int midi)
{
    static const int octave[12] = {
        99532, 105450, 111721, 118364, 125402, 132859,
        140759, 149129, 157997, 167392, 177345, 187891
    };
    int value = octave[midi % 12];
    return midi < 60 ? value >> (5 - midi / 12) : value << (midi / 12 - 5);
}

static void choose(int preset)
{
    synth.preset = preset;
    for (int i = 0; i < KNOBS; i++) {
        synth.level[i] = tones[preset].knobs[i];
    }
}

static Cons32DeviceStatus program(int voice, bool trigger)
{
    static const int left[8] = {8200, 4600, 1900, 3700, 8500, 6200, 7600, 5800};
    static const int right[8] = {8200, 1800, 4750, 3600, 6200, 8500, 5800, 7600};
    const Tone *t = &tones[voice == 0 ? 6 : voice < 4 ? 7 : synth.preset];
    const int *p = voice < 4 ? t->knobs : synth.level;
    uint32_t step = increment(pitch[voice]);
    int index = synth.bypass & FM_OFF ? 0 : p[INDEX];
    uint32_t dev = step * t->deviation / 16 * index;
    int a = p[ATTACK], d = p[DECAY], r = p[RELEASE];
    uint32_t values[22];
    values[0] = step;
    values[1] = step * t->ratio2 / 100;
    values[2] = step * t->ratio3 / 100;
    values[3] = step * t->ratio4 / 100;
    values[4] = serial;
    values[5] = 95000 / (1 + 2*a*a);
    values[6] = 95000 / (8 + 5*d*d);
    values[7] = p[SUSTAIN] * 261600;
    values[8] = 95000 / (10 + 3*r*r);
    values[9] = t->decay;
    values[10] = t->floor;
    values[11] = t->cascade;
    values[12] = t->split;
    values[13] = t->parallel * index / 16;
    values[14] = dev > 8388607 ? 8388607 : dev;
    values[15] = t->blend;
    values[16] = 510 + p[CUTOFF] * 840;
    values[17] = t->sweep;
    values[18] = t->damping;
    values[19] = !(synth.bypass & LP_OFF);
    values[20] = left[voice];
    values[21] = right[voice];
    SndDspEdit batch[22];
    int n = 0;
    for (int i = 0; i < 22; i++) {
        if (trigger || i != 4) {
            batch[n].index = voice * 32 + i;
            batch[n++].value = values[i];
        }
    }
    return snd_dsp_apply(batch, n);
}

static Cons32DeviceStatus refresh(void)
{
    SndDspEdit mix[2];
    mix[0].index = 28;
    mix[0].value = synth.bypass & ECHO_OFF ? 0 : synth.level[DELAY] * 950;
    mix[1].index = 29;
    mix[1].value = synth.bypass & ROOM_OFF ? 0 : synth.level[ROOM] * 1380;
    TRY(snd_dsp_apply(mix, 2));
    for (int v = 0; v < 8; v++) {
        if (pitch[v]) {
            TRY(program(v, false));
        }
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus strike(int v, int midi, uint32_t end)
{
    pitch[v] = midi;
    synth.note[v] = midi;
    ending[v] = end;
    serial = serial % 8388607 + 1;
    return program(v, true);
}

static Cons32DeviceStatus release(int v)
{
    SndDspEdit off;
    off.index = v * 32 + 4;
    off.value = 0;
    synth.note[v] = 0;
    return snd_dsp_apply(&off, 1);
}

/* F#m9, Dmaj9, Amaj7, E6/9. Two lead voices trade attacks across the bar. */
const int melody[4][16] = {
    {73, 0, 76, 0, 80, 0, 0, 78, 0, 76, 0, 73, 0, 69, 0, 0},
    {71, 0, 0, 73, 0, 76, 0, 69, 0, 0, 66, 0, 69, 0, 73, 0},
    {76, 0, 0, 73, 0, 71, 0, 69, 0, 73, 0, 0, 76, 0, 80, 0},
    {78, 0, 76, 0, 71, 0, 0, 68, 0, 71, 0, 73, 0, 0, 68, 71},
};
const int bass[16] = {1, 0, 0, 0, 0, 8, 0, 13, 1, 0, 0, 8, 0, 0, 13, 0};

static Cons32DeviceStatus advance(void)
{
    static const int chords[4][4] = {
        {42, 57, 64, 68}, {38, 57, 61, 64}, {33, 56, 61, 64}, {40, 56, 61, 66}
    };
    synth.step = (synth.step + 1) & 63;
    int bar = synth.step / 16, i = synth.step & 15;
    if (!synth.step && synth.auto_play && toured) {
        choose((synth.preset + 1) % 6);
        TRY(refresh());
    }
    toured = true;
    if (!i) {
        for (int v = 1; v < 4; v++) {
            TRY(strike(v, chords[bar][v], next_step + 14*STEP));
        }
    }
    if (bass[i]) {
        TRY(strike(0, chords[bar][0] + bass[i] - 1, next_step + (i % 8 ? 5100 : 18800)));
    }
    if (melody[bar][i]) {
        lead ^= 1;
        TRY(strike(4 + lead, melody[bar][i], next_step + 10900));
    }
    next_step += STEP;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus update(void)
{
    uint32_t now = *CONS32_DSP_FRAME;
    if ((*CONS32_DSP_STATUS & DSP_STATE) != DSP_RUNNING) {
        return CONS32_DEVICE_LOST;
    }
    for (int v = 0; v < 8; v++) {
        if (synth.note[v] && (int32_t)(now - ending[v]) >= 0) {
            TRY(release(v));
        }
    }
    if (synth.running && (int32_t)(now - next_step) >= 0) {
        TRY(advance());
    }
    return CONS32_DEVICE_OK;
}

static int piano(int ch)
{
    const char *keys = "awsedftgyhujk";
    for (int i = 0; i < 13; i++) {
        if (ch == keys[i]) {
            return 60 + i;
        }
    }
    return 0;
}

Cons32DeviceStatus key_up(int key)
{
    int midi = piano(key);
    for (int i = synth.running ? 6 : 4; i < 8; i++) {
        if (midi && synth.note[i] == midi) {
            TRY(release(i));
        }
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus control(int ch)
{
    int midi = piano(ch);
    if (midi) {
        int first = synth.running ? 6 : 4;
        live = (live + 1) & (7 - first);
        int v = first + live;
        for (int i = first; i < 8; i++) {
            if (!synth.note[i]) {
                v = i;
                break;
            }
        }
        for (int i = first; i < 8; i++) {
            if (synth.note[i] == midi) {
                v = i;
            }
        }
        return strike(v, midi, *CONS32_DSP_FRAME + 44100*4);
    }
    if (ch == ' ') {
        for (int i = 0; i < 8; i++) {
            TRY(release(i));
        }
        synth.running = !synth.running;
        next_step = *CONS32_DSP_FRAME;
        toured = false;
        synth.step = -1;
        return CONS32_DEVICE_OK;
    }
    if (ch >= '1' && ch <= '6') {
        choose(ch - '1');
        synth.auto_play = false;
    } else if (ch == 'm') {
        synth.auto_play = !synth.auto_play;
    } else if (ch == '[' || ch == ']') {
        synth.knob = (synth.knob + (ch == ']' ? 1 : 7)) & 7;
    } else if (ch == '+' || ch == '=' || ch == '-') {
        int n = synth.level[synth.knob] + (ch == '-' ? -1 : 1);
        synth.level[synth.knob] = n < 0 ? 0 : n > 16 ? 16 : n;
        synth.auto_play = false;
    } else if (ch == 'z' || ch == 'x' || ch == 'c' || ch == 'v') {
        synth.bypass ^= ch == 'z' ? FM_OFF : ch == 'x' ? LP_OFF : ch == 'c' ? ECHO_OFF : ROOM_OFF;
    } else {
        return CONS32_DEVICE_OK;
    }
    return refresh();
}

Cons32DeviceStatus sound_start(void)
{
    SndDspInfo info;
    if (FileRead("/DEMO/OVER.DSP", (uint8_t *)patch, sizeof(patch)) != sizeof(patch)) {
        return CONS32_DEVICE_INVALID;
    }
    TRY(snd_dsp_load(patch, sizeof(patch)));
    TRY(snd_dsp_info(&info));
    if (info.patch_id != 0x4f565402) {
        return CONS32_DEVICE_INVALID;
    }
    TRY(snd_dsp_play(info.patch_id, info.generation));
    TRY(snd_set_master(245, 245));
    choose(0);
    synth.auto_play = true;
    synth.running = true;
    synth.step = -1;
    TRY(refresh());
    next_step = *CONS32_DSP_FRAME;
    return update();
}
