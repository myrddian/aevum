// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "rotor.h"

/* The host side of ROTOR.DSP: patch.py and voice.asm define what each parameter does. */
#define PATCH_FILE "/DEMO/ROTOR.DSP"
#define FULL_LEVEL 4194303
#define INSTANT 4194303
#define RATIO(hundredths) ((hundredths) * 10486)
#define SETTINGS (PUMP - SUSTAIN + 1)

typedef struct {
    int attack, release; /* share of the remaining distance per sample, times 2^22 */
    int settings[SETTINGS]; /* SUSTAIN to PUMP */
} Tone;

/* settings: sustain, punch, glide, fall, ratio B, sub ratio, sync ratio, sync sweep, bend,
 * levels of A, B, sync and sub, cutoff, contour, damping, grit, vibrato, pump */
static const Tone tones[5] = {
    {200000, 9000,
     {19000, 13000, 600000, 1300, RATIO(100) + 3600, RATIO(50), RATIO(100), 9000, 900,
      8000, 6500, 9000, 7000, 2300, 12500, 12000, 32000, 0, -14000}},
    {1300, 650,
     {31000, 0, INSTANT, 260, RATIO(100) + 7300, RATIO(200), RATIO(200) + 5000, 0, 0,
      8000, 8000, 4500, 1200, 6800, 1800, 26000, 13000, 5000, -24000}},
    {90000, 2600,
     {25000, 7000, 9000, 520, RATIO(100) + 4700, RATIO(100), RATIO(150), 13000, 1200,
      6000, 6000, 8500, 3000, 9500, 10500, 18000, 27000, 24000, -4000}},
    {400000, 2600,
     {3500, 29000, INSTANT, 950, RATIO(200) + 5000, RATIO(100), RATIO(300), 4000, 2200,
      8000, 6000, 5000, 2500, 4200, 17500, 13000, 28000, 0, -9000}},
    {400000, 700,
     {0, 32000, INSTANT, 260, RATIO(400) + 9000, RATIO(276), RATIO(700), 0, 3800,
      9000, 2500, 900, 4200, 3600, 8000, 29000, 15000, 6000, 0}},
};
static const int left[S_VOICES] = {15500, 10500, 4000, 7600, 19500, 9000, 7600, 17500};
static const int right[S_VOICES] = {15500, 4000, 10500, 7600, 13500, 16500, 14500, 5000};

static uint32_t image[SND_DSP_V2_BYTES / 4];
static uint32_t ending[S_VOICES], serial;
static int installed[S_VOICES];
static bool held[S_VOICES];

/* Phase step of a MIDI note: 2^24 units a turn at 44.1 kHz. */
uint32_t increment(int midi)
{
    static const uint32_t octave[12] = {
        99532, 105450, 111721, 118364, 125402, 132859,
        140759, 149129, 157997, 167392, 177345, 187891
    };
    uint32_t value = octave[midi % 12];
    return midi < 60 ? value >> (5 - midi / 12) : value << (midi / 12 - 5);
}

static void edit(SndDspEdit *batch, uint32_t index, int value)
{
    batch->index = index;
    batch->value = (uint32_t)value & 0xffffffu;
}

static int install(SndDspEdit *batch, int voice, int tone)
{
    int count = 0;

    for (int i = 0; i < SETTINGS; i++) {
        edit(&batch[count++], voice * 32 + SUSTAIN + i, tones[tone].settings[i]);
    }
    edit(&batch[count++], voice * 32 + LEFT, left[voice]);
    edit(&batch[count++], voice * 32 + RIGHT, right[voice]);
    installed[voice] = tone + 1;
    return count;
}

/* A repeated tone sends only its pitch, trigger and level: four words, not 25.
 * Velocity runs to 128. The arpeggio also changes sides with each note. */
AevumDeviceStatus synth_note(int voice, int tone, int midi, int velocity, uint32_t end)
{
    SndDspEdit batch[VOICE_PARAMS];
    int base = voice * 32, count = 0;

    serial = serial % 8388607 + 1;
    edit(&batch[count++], base + PITCH, increment(midi) * 4);
    edit(&batch[count++], base + SERIAL, serial);
    edit(&batch[count++], base + LEVEL, FULL_LEVEL / 128 * velocity);
    edit(&batch[count++], base + SLEW, tones[tone].attack);
    if (installed[voice] != tone + 1) {
        count += install(&batch[count], voice, tone);
    } else if (voice == S_ARP) {
        bool swap = serial & 1;
        edit(&batch[count++], base + LEFT, swap ? right[voice] : left[voice]);
        edit(&batch[count++], base + RIGHT, swap ? left[voice] : right[voice]);
    }
    ending[voice] = end;
    held[voice] = true;
    return snd_dsp_apply(batch, count);
}

AevumDeviceStatus synth_expire(uint32_t now)
{
    SndDspEdit batch[S_VOICES * 2];
    int count = 0;

    for (int voice = 0; voice < S_VOICES; voice++) {
        if (held[voice] && (int32_t)(now - ending[voice]) >= 0) {
            edit(&batch[count++], voice * 32 + LEVEL, 0);
            edit(&batch[count++], voice * 32 + SLEW, tones[installed[voice] - 1].release);
            held[voice] = false;
        }
    }
    return count ? snd_dsp_apply(batch, count) : AEVUM_DEVICE_OK;
}

/* Open or close every voice's filter. The patch glides there. */
AevumDeviceStatus synth_sweep(int cutoff)
{
    SndDspEdit sweep;

    edit(&sweep, GLOBAL(SWEEP_TO), cutoff * 128);
    return snd_dsp_apply(&sweep, 1);
}

/* The room, echo, phaser and rhythm depth of each part of the piece. */
AevumDeviceStatus synth_mood(int part)
{
    static const int moods[PARTS][9] = {
        /* sweep, duck, blades, phaser, echo, feedback, room, decay, squeeze */
        {0, 0, 26000, 15000, 9000, 15000, 16000, 25000, 9000},
        {500, 24000, 0, 7000, 8000, 14000, 9000, 17000, 15000},
        {1200, 24000, 0, 5000, 9000, 15000, 10000, 19000, 15000},
        {300, 0, 27000, 17000, 15000, 20000, 20000, 28000, 8000},
        {1800, 25000, 0, 6000, 9000, 15000, 10000, 19000, 16000},
        {2200, 25000, 0, 9000, 10000, 16000, 11000, 20000, 16000},
        {0, 12000, 16000, 14000, 10000, 18000, 13000, 24000, 14000},
        {2800, 26000, 0, 6000, 9000, 15000, 10000, 19000, 17000},
        {3600, 26000, 0, 8000, 10000, 16000, 11000, 20000, 17000},
        {2600, 20000, 0, 12000, 12000, 18000, 17000, 27000, 13000},
    };
    static const uint8_t targets[9] = {
        SWEEP_TO, DUCK, BLADES, PHASER, ECHO, ECHO_FEEDBACK, ROOM, ROOM_DECAY, SQUEEZE
    };
    SndDspEdit batch[9];

    for (int i = 0; i < 9; i++) {
        edit(&batch[i], GLOBAL(targets[i]), moods[part][i] * (i ? 1 : 128));
    }
    return snd_dsp_apply(batch, 9);
}

static AevumDeviceStatus fixed_globals(void)
{
    SndDspEdit batch[6];

    edit(&batch[0], GLOBAL(VIBRATO_RATE), 2130); /* 5.6 Hz */
    edit(&batch[1], GLOBAL(PHASER_RATE), 72);    /* 0.19 Hz */
    edit(&batch[2], GLOBAL(PHASER_DEPTH), 7000);
    edit(&batch[3], GLOBAL(PHASER_CENTRE), -24000);
    edit(&batch[4], GLOBAL(DRIFT_RATE), 42); /* 0.11 Hz */
    edit(&batch[5], GLOBAL(MASTER), 27000);
    return snd_dsp_apply(batch, 6);
}

/* The pump and the blades start with the first beat and keep the tempo themselves. */
AevumDeviceStatus synth_beat(void)
{
    SndDspEdit rate;

    edit(&rate, GLOBAL(BEAT_RATE), 16777216 / (4 * STEP));
    return snd_dsp_apply(&rate, 1);
}

AevumDeviceStatus synth_start(void)
{
    SndDspInfo info;

    if (FileRead(PATCH_FILE, (uint8_t *)image, sizeof(image)) != sizeof(image)) {
        return AEVUM_DEVICE_INVALID;
    }
    TRY(snd_dsp_load(image, sizeof(image)));
    TRY(snd_dsp_info(&info));
    if (info.patch_id != PATCH_ID) {
        return AEVUM_DEVICE_INVALID;
    }
    TRY(snd_dsp_play(info.patch_id, info.generation));
    /* Install every opening tone before the first beat. */
    for (int voice = 0; voice < S_VOICES; voice++) {
        static const uint8_t opening[S_VOICES] = {
            T_BASS, T_STRINGS, T_STRINGS, T_STRINGS, T_LEAD, T_LEAD, T_LEAD, T_ARP
        };
        SndDspEdit batch[VOICE_PARAMS];
        TRY(snd_dsp_apply(batch, install(batch, voice, opening[voice])));
    }
    return fixed_globals();
}
