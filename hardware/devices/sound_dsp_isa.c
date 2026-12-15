// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sound_dsp.h"

enum opcode {
    NOP, LIT, PARAM, LOAD, STORE, ADD, SUB, AND, XOR, SHL, ASR, LT, SEL, CLIP, MUL, SETACC,
    MAC, GETACC, TABLE, RAMP, LEFT, RIGHT, SEND, VOICE, OR, WSET, WMAC, WGET, FSET, FMAC,
    WAVE, CONTROL, DREAD, DWRITE, INPUT
};

enum section { BODY, CTRL, FX };
enum { REG_T = 8, ACC_LOW, ACC_HIGH, LANE_WORDS };

typedef struct {
    uint32_t op, d, rx, ry, k;
    uint32_t voice, reg, local, param;
} Instruction;

static bool encoding_valid(uint32_t op, uint32_t d, uint32_t x, uint32_t y, uint32_t k)
{
    switch (op) {
    case NOP:
        return !(d | x | y | k);
    case LIT: case RAMP:
        return true;
    case PARAM: case LOAD:
        return !(x | y);
    case STORE:
        return !(d | y);
    case ADD: case SUB: case AND: case XOR: case SEL: case MUL: case OR:
        return k == 0;
    case SHL: case ASR:
        return !y && k <= 23;
    case LT: case SETACC: case MAC: case WSET: case WMAC:
        return !(d | k);
    case CLIP: case TABLE:
        return !(y | k);
    case GETACC: case VOICE:
        return !(x | y | k);
    case LEFT: case RIGHT: case SEND:
        return !(d | y | k);
    case WGET: case INPUT:
        return !(x | y) && k <= 1;
    case FSET: case FMAC:
        return !(d | x | y) && k < 16384;
    case WAVE:
        return !y && k < 16;
    case CONTROL:
        return !(x | y) && k < 64;
    case DREAD:
        return !(x | y) && k < 32768;
    case DWRITE:
        return !(d | y) && k < 32768;
    default:
        return false;
    }
}

static bool operand_valid(uint32_t op, uint32_t d, uint32_t k, enum section part, uint32_t stride)
{
    uint32_t params = part == BODY ? stride : 256;
    uint32_t locals = part == BODY ? stride : 16;
    switch (op) {
    case NOP: case LT: case SETACC: case MAC: case WSET: case WMAC:
        return true;
    case STORE:
        return k < locals;
    case LEFT: case RIGHT: case SEND:
        return part != CTRL;
    case PARAM:
        return d && k < params;
    case LOAD:
        return d && k < locals;
    case FSET: case FMAC:
        return (k & 63) < locals && (k >> 6) < params;
    case CONTROL:
        return d && part != CTRL;
    case DREAD: case INPUT:
        return d && part == FX;
    case DWRITE:
        return part == FX;
    default:
        return d != 0;
    }
}

static uint32_t decode(Instruction *i, uint32_t word, DspShape cfg, enum section part, uint32_t v)
{
    uint32_t op = word >> 26;
    uint32_t d = (word >> 23) & 7;
    uint32_t x = (word >> 20) & 7;
    uint32_t y = (word >> 17) & 7;
    uint32_t k = word & 0x1ffff;
    if ((!cfg.extended && op >= WSET) || !encoding_valid(op, d, x, y, k)) {
        return 1;
    }
    if (!operand_valid(op, d, k, part, cfg.stride)) {
        return 2;
    }
    uint32_t reg = DSP_CONTEXT + (v % 4) * LANE_WORDS;
    uint32_t local = part == BODY ? v * cfg.stride : (part == CTRL ? 256 : 320) + 16 * v;
    uint32_t p = part == BODY ? v * cfg.stride : 0;
    if (op == LIT) {
        k = word & 0x7fffff;
        if (k & 0x400000) {
            k |= 0x800000;
        }
    }
    *i = (Instruction){op, d, x, y, k, v, reg, DSP_LOCAL + local, DSP_PARAMS + p};
    return 0;
}

static int32_t signed24(uint32_t raw)
{
    return (int32_t)((raw & SOUND_PHASE_MASK) ^ 0x800000u) - 0x800000;
}

static int64_t saturate(int64_t x, unsigned bits)
{
    int64_t bound = INT64_C(1) << (bits - 1);
    return x < -bound ? -bound : x >= bound ? bound - 1 : x;
}

static int32_t rounded(int64_t x, uint32_t shift, uint32_t bits)
{
    int64_t half = INT64_C(1) << (shift - 1);
    int64_t truncated = ((x < 0 ? -x : x) + half) >> shift;
    return (int32_t)saturate(x < 0 ? -truncated : truncated, bits);
}

static int64_t read_acc(const uint8_t *state, uint32_t base)
{
    int64_t high = signed24(dsp_get(state, base + ACC_HIGH));
    return high * INT64_C(4294967296) + dsp_get(state, base + ACC_LOW);
}

static uint32_t accumulate(uint8_t *state, Instruction i, int32_t x, int32_t y)
{
    bool narrow = i.op == SETACC || i.op == MAC;
    if (i.op == FSET || i.op == FMAC) {
        x = signed24(dsp_get(state, i.local + (i.k & 63)));
        y = signed24(dsp_get(state, i.param + (i.k >> 6)));
    } else if (narrow) {
        x = sound_signed_i16((uint32_t)x & 65535);
        y = sound_signed_i16((uint32_t)y & 65535);
    }
    int64_t a = (int64_t)x * y;
    if (i.op == MAC || i.op == WMAC || i.op == FMAC) {
        a += read_acc(state, i.reg);
    }
    uint64_t bits = (uint64_t)saturate(a, narrow ? 40 : 56);
    dsp_put(state, i.reg + ACC_LOW, (uint32_t)bits);
    dsp_put(state, i.reg + ACC_HIGH, (uint32_t)(bits >> 32) & SOUND_PHASE_MASK);
    return 0;
}

static uint32_t interpolate(const uint8_t *state, uint32_t phase, uint32_t bank)
{
    uint32_t base = DSP_TABLE + bank * 512;
    uint32_t i = phase >> 15;
    int32_t a = sound_signed_i16(dsp_get(state, base + i));
    int32_t b = sound_signed_i16(dsp_get(state, base + ((i + 1) & 511)));
    int32_t fraction = (int32_t)((phase >> 1) & 16383);
    return (uint32_t)(a + rounded((int64_t)(b - a) * fraction, 14, 24));
}

/* Interleaving makes each result visible before the next issue for this lane.
 * No other lane can observe its registers. Delay writes commit in issue order. */
static uint32_t execute(uint8_t *state, Instruction i)
{
    uint32_t x = dsp_get(state, i.reg + i.rx);
    uint32_t y = dsp_get(state, i.reg + i.ry);
    int32_t a = signed24(x), b = signed24(y);
    int32_t qx = sound_signed_i16(x & 65535);
    uint32_t k = i.k;
    switch (i.op) {
    case LIT: return k;
    case PARAM: return dsp_get(state, i.param + k);
    case LOAD: return dsp_get(state, i.local + k);
    case STORE:
        dsp_put(state, i.local + k, x);
        return 0;
    case ADD: return x + y;
    case SUB: return x - y;
    case AND: return x & y;
    case XOR: return x ^ y;
    case OR: return x | y;
    case SHL: return x << k;
    case ASR: return (uint32_t)sound_asr(a, k);
    case LT:
        dsp_put(state, i.reg + REG_T, a < b);
        return 0;
    case SEL: return dsp_get(state, i.reg + REG_T) ? x : y;
    case CLIP: return (uint32_t)clamp_i16(a);
    case MUL: return (uint32_t)rounded(qx * sound_signed_i16(y & 65535), 15, 16);
    case SETACC: case MAC: case WSET: case WMAC: case FSET: case FMAC:
        return accumulate(state, i, a, b);
    case GETACC: return (uint32_t)rounded(read_acc(state, i.reg), 15, 16);
    case WGET: return (uint32_t)rounded(read_acc(state, i.reg), 22 + k, 24);
    case TABLE: return (uint32_t)sound_signed_i16(dsp_get(state, DSP_TABLE + (x >> 15)));
    case WAVE: return interpolate(state, x, k);
    case RAMP:
        return b - a > (int32_t)k ? x + k : a - b > (int32_t)k ? x - k : y;
    case LEFT: case RIGHT: case SEND: {
        uint32_t target = DSP_LEFT + i.op - LEFT;
        dsp_put(state, target, dsp_get(state, target) + (uint32_t)qx);
        return 0;
    }
    case VOICE: return i.voice;
    case CONTROL: return dsp_get(state, DSP_LOCAL + 256 + k);
    case DREAD: case DWRITE: {
        uint32_t index = DSP_DELAY + ((dsp_get(state, DSP_RING) + k) & 32767);
        if (i.op == DREAD) {
            return (uint32_t)sound_signed_i16(dsp_get(state, index));
        }
        dsp_put(state, index, x & 65535);
        return 0;
    }
    case INPUT: return dsp_get(state, DSP_DRY_L + k);
    default: return 0;
    }
}

static void issue_group(uint8_t *state, DspShape cfg, uint32_t slot)
{
    enum section part = CTRL;
    uint32_t pc = cfg.length + slot;
    uint32_t first_voice = 0;
    uint32_t body = cfg.control ? cfg.control + 8 : 0;
    uint32_t fx = body + cfg.voices * cfg.length + 8;
    bool clear = slot == 0;
    if (slot >= fx) {
        part = FX;
        pc = cfg.length + cfg.control + slot - fx;
        clear = slot == fx;
        if (clear) {
            for (uint32_t side = 0; side < 2; side++) {
                int32_t dry = dsp_clip21(dsp_signed(dsp_get(state, DSP_LEFT + side)));
                dsp_put(state, DSP_DRY_L + side, (uint32_t)dry);
                dsp_put(state, DSP_LEFT + side, 0);
            }
        }
    } else if (slot >= body && slot < fx - 8) {
        part = BODY;
        pc = ((slot - body) / 4) % cfg.length;
        first_voice = ((slot - body) / (4 * cfg.length)) * 4;
        clear = pc == 0;
    } else if (slot >= cfg.control) {
        return;
    }
    if (clear) {
        for (uint32_t i = 0; i < 4 * LANE_WORDS; i++) {
            dsp_put(state, DSP_CONTEXT + i, 0);
        }
    }
    for (uint32_t lane = 0; lane < 4; lane++) {
        uint32_t index = part == BODY ? pc : pc + lane;
        uint32_t word = dsp_get(state, DSP_CODE + index);
        if (!word) {
            continue;
        }
        Instruction i;
        uint32_t voice = first_voice + lane;
        uint32_t reason = decode(&i, word, cfg, part, voice);
        if (reason) {
            uint32_t location = ((index & 256) << 13) | (voice << 16) | ((index & 255) << 8);
            dsp_put(state, DSP_FAILURE, reason | location);
            return;
        }
        uint32_t result = execute(state, i);
        if (i.d) {
            dsp_put(state, i.reg + i.d, result & SOUND_PHASE_MASK);
        }
    }
}

/* One CPU edge spans four local slots. Quiet CPU windows may deliver many
 * edges together. Account for handoffs and drain even when all words are NOPs. */
void sound_dsp_progress(uint8_t *state, uint32_t edges)
{
    uint32_t age = dsp_get(state, DSP_AGE);
    uint32_t until = age + edges > 348 ? 348 : age + edges;
    dsp_put(state, DSP_AGE, until);
    if (until <= 20 || age >= 340 || dsp_get(state, DSP_FAILURE)) {
        return;
    }
    DspShape cfg = dsp_shape(dsp_get(state, DSP_SHAPE));
    uint32_t end = 20 + dsp_cost(cfg) / 4 + (cfg.control ? 2 : 0) + (cfg.effects ? 2 : 0);
    for (uint32_t group = age < 20 ? 20 : age; group < until && group < end; group++) {
        issue_group(state, cfg, (group - 20) * 4);
        if (dsp_get(state, DSP_FAILURE)) {
            break;
        }
    }
}
