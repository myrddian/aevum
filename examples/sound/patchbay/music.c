// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "bay.h"

#define SIXTEENTH 6615u
static uint32_t next, end[VOICES], trigger, sample_channel;
static bool running;
Patch active;

static uint32_t increment(int midi)
{
    static const int octave[12] = {
        99532, 105450, 111721, 118364, 125402, 132859,
        140759, 149129, 157997, 167392, 177345, 187891
    };
    uint32_t step = octave[midi % 12];
    return midi < 60 ? step >> (5 - midi/12) : step << (midi/12 - 5);
}

static Cons32DeviceStatus params(int v, int midi, bool start)
{
    static const int ratio[17] = {25, 50, 75, 99, 100, 101, 125, 150, 175,
                                   199, 200, 201, 250, 300, 350, 400, 500};
    static const int left[8] = {7000, 3900, 1800, 3300, 7300, 5350, 6200, 5100};
    static const int right[8] = {7000, 1750, 3900, 3100, 5350, 7300, 5100, 6200};
    SndDspEdit batch[10];
    uint32_t values[10];
    int *k = active.knob;
    values[0] = increment(midi);
    values[1] = values[0]*ratio[k[RATIO]]/100;
    values[2] = 80 + 14*k[SPEED]*k[SPEED];
    values[3] = trigger;
    values[4] = k[DEPTH]*1970;
    values[5] = 850 + k[COLOR]*760;
    values[6] = 31700 - k[RESO]*1150;
    values[7] = 95000 / (18 + 2*k[RELEASE]*k[RELEASE]);
    values[8] = left[v];
    values[9] = right[v];
    int n = 0;
    for (int i = 0; i < 10; i++) {
        if (start || i != 3) {
            batch[n].index = 32*v+i;
            batch[n].value = values[i];
            n++;
        }
    }
    return snd_dsp_apply(batch, n);
}

static Cons32DeviceStatus note(int v, int midi, uint32_t deadline)
{
    end[v] = deadline;
    ui.notes[v] = midi;
    trigger = trigger % 8388607 + 1;
    return params(v, midi, true);
}

static Cons32DeviceStatus off(int v)
{
    SndDspEdit edit;
    edit.index = v*32 + 3;
    edit.value = 0;
    ui.notes[v] = 0;
    return snd_dsp_apply(&edit, 1);
}

static Cons32DeviceStatus mute_sample(void)
{
    uint32_t pos;
    if (sample_channel && !snd_sample_position(sample_channel, &pos)) {
        TRY(snd_sample_stop(sample_channel));
    }
    sample_channel = 0;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus transport(void)
{
    for (int v = 0; v < VOICES; v++) {
        TRY(off(v));
    }
    TRY(mute_sample());
    ui.playing = !ui.playing;
    ui.step = -1;
    next = *CONS32_DSP_FRAME;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus adjust(void)
{
    SndDspEdit wet;
    for (int i = 0; i < WARP; i++) {
        active.knob[i] = patch.knob[i];
    }
    wet.index = 28;
    wet.value = active.knob[SPACE]*1140;
    TRY(snd_dsp_apply(&wet, 1));
    for (int v = 0; v < VOICES; v++) {
        if (ui.notes[v]) {
            TRY(params(v, ui.notes[v], false));
        }
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus install(void)
{
    ui.status = compile();
    if (ui.status != LIVE) {
        return CONS32_DEVICE_OK;
    }
    /* Until validation succeeds all writes are to CPU memory or PP scratch.
     * The previous DSP graph keeps running on a rejected edit. */
    TRY(generate());
    seal();
    TRY(snd_dsp_validate(image, sizeof(image)));
    if (running) {
        TRY(mute_sample());
        TRY(snd_dsp_stop());
    }
    TRY(sample_upload());
    TRY(snd_dsp_load(image, sizeof(image)));
    SndDspInfo info;
    TRY(snd_dsp_info(&info));
    TRY(snd_dsp_play(info.patch_id, info.generation));
    TRY(snd_set_master(234, 234));
    running = true;
    active = patch;
    ui.spare = 1280-ui.cost;
    memset(ui.notes, 0, sizeof(ui.notes));
    TRY(adjust());
    ui.step = -1;
    next = *CONS32_DSP_FRAME;
    return tick();
}

static Cons32DeviceStatus strike(int midi, int pan)
{
    SndSamplePlay spec = {0, 0, 16384, 0, 0, 0, 48, 0, 0};
    spec.sample = pluck;
    spec.rate = increment(midi)*2;
    spec.pan = pan;
    TRY(mute_sample());
    return snd_sample_play(&spec, 40, &sample_channel);
}

/* Four bars in D minor. The offbeat GUS pluck plays the PP table at
 * 512 sample points per cycle, alongside six sequenced DSP voices. */
static Cons32DeviceStatus step(void)
{
    static const int chord[4][5] = {
        {38, 53, 57, 60, 64}, {34, 53, 57, 62, 65},
        {41, 52, 57, 60, 64}, {36, 52, 55, 62, 67}
    };
    static const int melody[4][16] = {
        {69,0,0,72,0,0,76,0,0,74,0,0,69,0,65,0},
        {65,0,69,0,0,72,0,0,74,0,0,69,0,0,67,0},
        {69,0,0,64,0,0,65,0,0,69,0,0,72,0,76,0},
        {74,0,72,0,0,67,0,0,64,0,0,67,0,0,72,0}
    };
    static const int arp[16] = {0,2,4,0,0,1,0,3,0,0,4,0,0,2,0,3};
    ui.step = (ui.step+1)&63;
    int i = ui.step&15, bar = ui.step/16;
    const int *c = chord[bar];
    if (!i || i == 7 || i == 10) {
        TRY(note(0, c[0] + (i == 7 ? 12 : 0), next + (i ? 9400 : 26500)));
    }
    if (!i) {
        for (int v = 1; v < 4; v++) {
            TRY(note(v, c[v], next + 12*SIXTEENTH));
        }
    }
    if (melody[bar][i]) {
        TRY(note(4 + ((i/2)&1), melody[bar][i], next + 10700));
    }
    if (ui.rhythm && arp[i]) {
        TRY(strike(c[arp[i]], i&2 ? 64 : 192));
    }
    next += SIXTEENTH;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus tick(void)
{
    uint32_t now = *CONS32_DSP_FRAME;
    if ((*CONS32_DSP_STATUS & DSP_STATE) != DSP_RUNNING) {
        return CONS32_DEVICE_LOST;
    }
    for (int v = 0; v < VOICES; v++) {
        if (ui.notes[v] && (int32_t)(now-end[v]) >= 0) {
            TRY(off(v));
        }
    }
    if (ui.playing && (int32_t)(now-next) >= 0) {
        TRY(step());
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus manual(int key, bool down)
{
    static int last;
    const char *keys = "awsedftgyhujk";
    int i = 0;
    while (keys[i] && keys[i] != key) {
        i++;
    }
    if (!keys[i]) {
        return CONS32_DEVICE_OK;
    }
    int first = ui.playing ? 6 : 0;
    int slot = -1;
    for (int v = first; v < VOICES; v++) {
        if (ui.notes[v] == i+60) {
            return down ? CONS32_DEVICE_OK : off(v);
        }
        if (!ui.notes[v] && slot < 0) {
            slot = v;
        }
    }
    if (!down) {
        return CONS32_DEVICE_OK;
    }
    if (slot < 0) {
        last = (last + 1) % (VOICES-first);
        slot = first + last;
    }
    return note(slot, i+60, *CONS32_DSP_FRAME + 176400);
}
