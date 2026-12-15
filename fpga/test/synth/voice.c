// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// C17 arithmetic oracle for the first chord of the dual-oscillator test.
// Explicit arithmetic approximates no time. Each call advances one sample.
#include <math.h>
#include <stdint.h>

static int32_t state[16][7];

static int32_t clamp(int32_t x)
{
    return x < -32768 ? -32768 : x > 32767 ? 32767 : x;
}

static int32_t quantize(int64_t x)
{
    int64_t magnitude = x < 0 ? -x : x;
    int32_t rounded = (int32_t)((magnitude + 16384) / 32768);
    return clamp(x < 0 ? -rounded : rounded);
}

static uint32_t frequency(int32_t key, int32_t cents)
{
    double ratio = exp2((key - 69 + cents / 100.0) / 12);
    return (uint32_t)lround(440.0 * 16777216 / 44100 * ratio);
}

static const double tau = 6.283185307179586;

void instrument(uint32_t *p, uint32_t *table)
{
    const int32_t note[] = {45,52,60,67};
    const int32_t detune[] = {-12,-3,4,11};
    const int32_t left[] = {6900,4200,2300,1400};
    const int32_t right[] = {1300,3000,5100,5600};
    for (int32_t v=0; v<16; v++, p+=16) {
        int32_t rank = v%4;
        int32_t key = note[v/4] + (rank==3 ? 12 : 0);
        p[0] = frequency(key, detune[rank]);
        p[3] = frequency(key, detune[rank]+5);
        p[1] = p[4] = 10400;
        p[2] = p[5] = 1000;
        p[6] = 6400;
        p[7] = 25000;
        p[8] = 12200;
        p[9] = 26900;
        p[11] = left[rank];
        p[12] = right[rank];
    }
    for (int32_t i=0; i<256; i++) {
        double angle = i*tau/256;
        double saw = 0, soft = 0;
        for (int32_t h=1; h<=24; h++) {
            saw += sin(angle*h)/h*(1-h/25.0);
            if (h%2) soft += sin(angle*h)/(h*h);
        }
        table[2*i] = (uint32_t)lround(23000*soft);
        table[2*i+1] = (uint32_t)lround(15600*saw);
    }
}

void controls(uint32_t *p, int32_t frame)
{
    for (int32_t v=0; v<16; v++, p+=16) {
        if (frame%256 == 64) p[10] = (uint32_t)lround(22800*fmin(1,frame/12000.0));
        if (frame%256 == 128) {
            double b = 0.5-0.5*cos(tau*frame/88200);
            p[6] = (uint32_t)lround(4300+b*10600);
            p[8] = (uint32_t)lround(8100+b*5400);
        }
        if (frame%256 == 192 && v%2 == (frame/256)%2) {
            uint32_t mix = (uint32_t)lround(1200+8900*(0.5-0.5*cos(tau*frame/352800)));
            p[1] = p[4] = 11400-mix;
            p[2] = p[5] = mix;
        }
    }
}

void reference_mix(const uint32_t *p, const uint32_t *table, int32_t *left, int32_t *right)
{
    *left = 0;
    *right = 0;
    for (int32_t v=0; v<16; v++, p+=16) {
        int32_t *s = state[v];
        int64_t acc = 0;
        for (int32_t k=0; k<2; k++) {
            s[k] = (s[k] + (int32_t)p[3*k]) % 16777216;
            int32_t slot = 2*(s[k]/65536);
            acc += (int64_t)(int32_t)table[slot] * p[3*k+1];
            acc += (int64_t)(int32_t)table[slot+1] * p[3*k+2];
        }
        int32_t x = quantize(acc);
        for (int32_t k=2; k<=4; k+=2) {
            int32_t f = (int32_t)p[k+4];
            int32_t damp = (int32_t)p[k+5];
            s[k] = clamp(s[k]+quantize(f*s[k+1]));
            int32_t high = clamp(x-s[k]-quantize(damp*s[k+1]));
            s[k+1] = clamp(s[k+1]+quantize(f*high));
            x = s[k];
        }
        int32_t target = (int32_t)p[10];
        int32_t slope = target-s[6];
        s[6] += slope>256 ? 256 : slope< -256 ? -256 : slope;
        x = quantize(x*s[6]);
        *left += quantize(x*(int32_t)p[11]);
        *right += quantize(x*(int32_t)p[12]);
    }
}
