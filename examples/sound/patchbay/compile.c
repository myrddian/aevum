// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "bay.h"

/* C32D v2. A generated voice uses state 0..7 for persistent integrators
 * and 8..15 for this sample's module outputs, in dependency order. */
enum { LIT=1, PARAM, LOAD, STORE, ADD, SUB, AND, XOR, SHL, ASR, LT, SEL, CLIP, MUL,
       RAMP=19, LEFT, RIGHT, WSET=25, WGET=27, WAVE=30, DREAD=32, DWRITE, INPUT };
uint32_t image[SND_DSP_V2_BYTES / 4];
static uint32_t pc;
static int mark[SOURCES];
static const int first[SOURCES] = {MOD_A, MOD_B, 0, 0, MIX_X, RING_X, DRIVE, SIGNAL};
static const int count[SOURCES] = {1, 1, 0, 0, 2, 2, 1, 2};

static uint32_t word(uint32_t op, uint32_t d, uint32_t x, uint32_t y, uint32_t k)
{
    return (op << 26) | (d << 23) | (x << 20) | (y << 17) | k;
}

static void emit(uint32_t op, uint32_t d, uint32_t x, uint32_t y, uint32_t k)
{
    if (pc < 512) {
        image[8 + pc] = word(op, d, x, y, k);
    }
    pc++;
}

static void input(int port, int reg)
{
    int src = patch.port[port];
    if (src == NO_SRC) {
        emit(LIT, reg, 0, 0, 0);
    } else {
        emit(LOAD, reg, 0, 0, 8 + src);
    }
}

/* The final VCA always follows the gate. ENV is a separate decay signal
 * that can be patched to a modulator without changing the release. */
static void envelopes(void)
{
    emit(PARAM, 1, 0, 0, 3);
    emit(LOAD, 2, 0, 0, 7);
    emit(STORE, 0, 1, 0, 7);
    emit(LOAD, 3, 0, 0, 6);
    emit(LIT, 4, 0, 0, 4185600);
    emit(LT, 0, 2, 1, 0);
    emit(SEL, 3, 4, 3, 0);
    emit(LIT, 5, 0, 0, 640);
    emit(WSET, 0, 3, 5, 0);
    emit(WGET, 5, 0, 0, 0);
    emit(SUB, 3, 3, 5, 0);
    emit(STORE, 0, 3, 0, 6);
    emit(ASR, 3, 3, 0, 7);
    emit(STORE, 0, 3, 0, 8+ENV);
    emit(LOAD, 6, 0, 0, 5);
    emit(PARAM, 5, 0, 0, 7);
    emit(WSET, 0, 6, 5, 0);
    emit(WGET, 2, 0, 0, 0);
    emit(SUB, 2, 6, 2, 0);
    emit(RAMP, 2, 2, 0, 1);
    emit(RAMP, 6, 6, 4, 14800);
    emit(LT, 0, 0, 1, 0);
    emit(SEL, 6, 6, 2, 0);
    emit(STORE, 0, 6, 0, 5);
    emit(ASR, 6, 6, 0, 7);
}

static void osc(int node)
{
    emit(LOAD, 1, 0, 0, node);
    emit(PARAM, 2, 0, 0, node);
    emit(ADD, 1, 1, 2, 0);
    emit(STORE, 0, 1, 0, node);
    if (node != LFO && patch.port[node] != NO_SRC) {
        input(node, 2);
        emit(PARAM, 3, 0, 0, 4);
        emit(MUL, 2, 2, 3, 0);
        emit(SHL, 2, 2, 0, 9);
        emit(ADD, 1, 1, 2, 0);
    }
    emit(WAVE, 1, 1, 0, node == A ? 1 : 0);
}

static void filter(void)
{
    input(SIGNAL, 1);
    emit(PARAM, 2, 0, 0, 5);
    if (patch.port[CUTOFF_CV] != NO_SRC) {
        input(CUTOFF_CV, 3);
        emit(ASR, 3, 3, 0, 2);
        emit(ADD, 2, 2, 3, 0);
        emit(LIT, 3, 0, 0, 600);
        emit(LT, 0, 2, 3, 0);
        emit(SEL, 2, 3, 2, 0);
    }
    emit(LOAD, 3, 0, 0, 3);
    emit(LOAD, 4, 0, 0, 4);
    emit(MUL, 5, 4, 2, 0);
    emit(ADD, 3, 3, 5, 0);
    emit(CLIP, 3, 3, 0, 0);
    emit(STORE, 0, 3, 0, 3);
    emit(PARAM, 5, 0, 0, 6);
    emit(MUL, 5, 5, 4, 0);
    emit(ADD, 5, 5, 3, 0);
    emit(SUB, 5, 1, 5, 0);
    emit(CLIP, 5, 5, 0, 0);
    emit(MUL, 5, 5, 2, 0);
    emit(ADD, 4, 4, 5, 0);
    emit(CLIP, 4, 4, 0, 0);
    emit(STORE, 0, 4, 0, 4);
    emit(ADD, 1, 3, 0, 0);
}

static void module(int node)
{
    if (node <= LFO) {
        osc(node);
    } else if (node == MIX) {
        input(MIX_X, 1);
        input(MIX_Y, 2);
        emit(ADD, 1, 1, 2, 0);
        emit(ASR, 1, 1, 0, 1);
    } else if (node == RING) {
        input(RING_X, 1);
        input(RING_Y, 2);
        emit(MUL, 1, 1, 2, 0);
    } else if (node == FOLD) {
        /* Reflect around each end of the signed 16-bit interval. */
        input(DRIVE, 1);
        emit(SHL, 1, 1, 0, 2);
        emit(LIT, 2, 0, 0, 32768);
        emit(ADD, 1, 1, 2, 0);
        emit(SHL, 1, 1, 0, 7);
        emit(ASR, 1, 1, 0, 7);
        emit(SUB, 3, 0, 1, 0);
        emit(LT, 0, 1, 0, 0);
        emit(SEL, 1, 3, 1, 0);
        emit(SUB, 1, 1, 2, 0);
        emit(CLIP, 1, 1, 0, 0);
    } else if (node == LOW) {
        filter();
    } else {
        return;
    }
    emit(STORE, 0, 1, 0, 8 + node);
}

/* A grey node means there is an instantaneous feedback path. */
static int visit(int node)
{
    if (node == NO_SRC || mark[node] == 2) {
        return LIVE;
    }
    if (mark[node] == 1) {
        return LOOP;
    }
    mark[node] = 1;
    for (int i = 0; i < count[node]; i++) {
        int error = visit(patch.port[first[node] + i]);
        if (error) {
            return error;
        }
    }
    mark[node] = 2;
    module(node);
    return LIVE;
}

static void output(void)
{
    input(OUTPUT, 1);
    emit(MUL, 1, 1, 6, 0);
    for (int i = 0; i < 2; i++) {
        emit(PARAM, 2, 0, 0, 8+i);
        emit(MUL, 2, 1, 2, 0);
        emit(LEFT+i, 0, 2, 0, 0);
    }
}

/* Four-lane FX. L and R use staggered taps and half-gain feedback. */
static void fx(int op, int d, int x, int y, int l, int r)
{
    emit(op, d, x, y, l);
    emit(op, d, x, y, r);
    emit(0, 0, 0, 0, 0);
    emit(0, 0, 0, 0, 0);
}

static void echo(void)
{
    fx(INPUT, 1, 0, 0, 0, 1);
    fx(DREAD, 2, 0, 0, 12922, 6309);
    fx(ASR, 3, 2, 0, 1, 1);
    fx(ADD, 3, 1, 3, 0, 0);
    fx(CLIP, 3, 3, 0, 0, 0);
    fx(DWRITE, 0, 3, 0, 0, 1);
    fx(PARAM, 4, 0, 0, 28, 28);
    fx(MUL, 2, 2, 4, 0, 0);
    fx(ADD, 1, 1, 2, 0, 0);
    fx(CLIP, 1, 1, 0, 0, 0);
    emit(LEFT, 0, 1, 0, 0);
    emit(RIGHT, 0, 1, 0, 0);
    emit(0, 0, 0, 0, 0);
    emit(0, 0, 0, 0, 0);
}

static uint32_t crc(void)
{
    static uint32_t table[256];
    const uint8_t *data = (const uint8_t *)image;
    uint32_t sum = 0xffffffffu;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t v = i;
        for (int j = 0; j < 8; j++) {
            v = (v >> 1) ^ ((v & 1) ? 0xedb88320u : 0);
        }
        table[i] = v;
    }
    for (uint32_t i = 0; i < sizeof(image); i++) {
        if (i == 28) {
            i = 32;
        }
        sum = (sum >> 8) ^ table[(sum ^ data[i]) & 255];
    }
    return ~sum;
}

int compile(void)
{
    pc = 0;
    memset(mark, 0, sizeof(mark));
    memset(image, 0, sizeof(image));
    if (patch.port[OUTPUT] == NO_SRC) {
        return UNWIRED;
    }
    envelopes();
    if (visit(patch.port[OUTPUT])) {
        return LOOP;
    }
    if ((mark[RING] && (patch.port[RING_X] == NO_SRC || patch.port[RING_Y] == NO_SRC)) ||
        (mark[LOW] && patch.port[SIGNAL] == NO_SRC) ||
        (mark[FOLD] && patch.port[DRIVE] == NO_SRC) || (!mark[A] && !mark[B])) {
        return UNWIRED;
    }
    output();
    uint32_t length = pc;
    echo();
    uint32_t fx_words = pc - length;
    ui.cost = VOICES * length + fx_words + 8;
    if (length > 256 || pc > 512 || ui.cost > 1280) {
        return FULL;
    }
    image[0] = 0x44323343u;
    image[1] = 0x20002u;
    image[2] = 0x50415402u;
    image[3] = 0x80000000u | ((fx_words/4) << 24) | ((VOICES-1) << 8) | (length-1);
    image[4] = 44100;
    image[5] = sizeof(image)/4 - 8;
    return LIVE;
}

void seal(void)
{
    image[7] = crc();
}
