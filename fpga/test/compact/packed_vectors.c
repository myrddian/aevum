// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdint.h>
#include <stdio.h>

static uint32_t next(void)
{
    static uint32_t state = 32;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static int64_t element(uint32_t x, int sign, unsigned w)
{
    int64_t range = 1 << w;
    return sign && x >= range / 2 ? (int64_t)x - range : x;
}

static uint32_t oracle(unsigned op, int sign, unsigned w, uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t result = op == 15 ? c : 0;
    uint32_t mask = (1u << w) - 1;
    int64_t low = sign ? -(1 << (w - 1)) : 0;
    int64_t high = low + mask;
    for (unsigned shift = 0; shift < 32; shift += w) {
        uint32_t x = (a >> shift) & mask;
        uint32_t y = (b >> shift) & mask;
        uint32_t z = (c >> shift) & mask;
        int64_t l = element(x, sign, w);
        int64_t r = element(y, sign, w);
        int64_t v = (op & 1) ? l - r : l + r;
        switch (op) {
        case 2: v = l < r ? -1 : 0; break;
        case 3: v = z > mask / 2 ? x : y; break;
        case 4: v = l < r ? l : r; break;
        case 5: v = l > r ? l : r; break;
        case 6: v = l < 0 ? -l : l; break;
        case 8:
        case 9: v = v < low ? low : v > high ? high : v; break;
        case 10: v = y >= w ? 0 : x << y; break;
        case 11: v = y >= w ? 0 : x >> y; break;
        case 12:
            v = element(x, 1, w);
            for (unsigned i = 0; i < y && i < w; i++) {
                v = (v - (v < 0)) / 2;
            }
            break;
        case 13: v = l * r; break;
        case 14: v = l * r + z; break;
        case 15:
            result += (uint32_t)(l * r);
            continue;
        default: break;
        }
        result |= ((uint32_t)v & mask) << shift;
    }
    return result;
}

int main(void)
{
    for (unsigned mode = 0; mode < 3; mode++) {
        for (int sign = 0; sign < 2; sign++) {
            for (unsigned op = 0; op < 16; op++) {
                if (op == 7) {
                    continue;
                }
                for (unsigned i = 0; i < 1024; i++) {
                    uint32_t a = i < 256 ? (i >> 4) * 0x11111111u : next();
                    uint32_t b = i < 256 ? (i & 15) * 0x11111111u : next();
                    if (op >= 10 && op <= 12 && (i & 1)) {
                        b &= 0x0f0f0f0fu;
                    }
                    uint32_t c = next();
                    uint32_t expected = oracle(op, sign, 4u << mode, a, b, c);
                    printf("%x %d %x %08x %08x %08x %08x\n", mode, sign, op, a, b, c, expected);
                }
            }
        }
    }
}
