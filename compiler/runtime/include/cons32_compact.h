// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef CONS32_COMPACT_H
#define CONS32_COMPACT_H

#include <cons32.h>
#include <cons32_gfx2.h>

/* Read features only after the IRQ bit 8 probe. Other V2 machines retain
 * the legacy voice layout. STATUS is absent on V1 machines. The compact
 * profile reads 24: Graphics V2 and the I/O adapter, without system copies. */
#define CONS32_COMPACT_PROFILE(features) \
    ((features) == 24u && (*CONS32_GFX2_STATUS & CONS32_GFX2_INLINE_CP) != 0)

/* Only for spec/devices/mister-compact-v2.md. The global SOUND_* and synth
 * registers are shared. The reference CHANNEL_LENGTH and loop fields are not. */
#define CONS32_COMPACT_SAMPLE_BYTES 4194304u
#define CONS32_COMPACT_VOICES 12u
#define CONS32_COMPACT_RAMP_STATUS ((__device uint32_t *)0xF005B01Cu)
#define CONS32_COMPACT_PCM(n, off) ((__device uint32_t *)(0xF005B100u + 64u * (n) + (off)))

/* Pointers count sample points, END is inclusive. Stop before setting them. */
#define CONS32_COMPACT_START(n) CONS32_COMPACT_PCM(n, 0x00u)
#define CONS32_COMPACT_END(n) CONS32_COMPACT_PCM(n, 0x04u)
#define CONS32_COMPACT_CURRENT(n) CONS32_COMPACT_PCM(n, 0x08u)
#define CONS32_COMPACT_RATE(n) CONS32_COMPACT_PCM(n, 0x10u)
#define CONS32_COMPACT_VOLUME(n) CONS32_COMPACT_PCM(n, 0x14u)
#define CONS32_COMPACT_PAN(n) CONS32_COMPACT_PCM(n, 0x18u)
#define CONS32_COMPACT_CONTROL(n) CONS32_COMPACT_PCM(n, 0x1Cu)
/* Bits 0..3 retain CHANNEL_PLAY, CHANNEL_16_BIT, CHANNEL_IRQ and CHANNEL_FILTER. */
#define CONS32_COMPACT_INTERPOLATE (1u << 4)
#define CONS32_COMPACT_PING_PONG (1u << 5)
#define CONS32_COMPACT_LOOP (1u << 6)

#define CONS32_COMPACT_RAMP(n) CONS32_COMPACT_PCM(n, 0x24u)
#define CONS32_COMPACT_RAMP_CONTROL(n) CONS32_COMPACT_PCM(n, 0x28u)
#define CONS32_COMPACT_PHASE(n) ((const __device uint32_t *)CONS32_COMPACT_PCM(n, 0x2Cu))
#define CONS32_COMPACT_RAMP_ENABLE 1u
#define CONS32_COMPACT_RAMP_DOWN 2u
#define CONS32_COMPACT_RAMP_REPEAT 4u
#define CONS32_COMPACT_RAMP_BOUNCE 8u
#define CONS32_COMPACT_RAMP_IRQ 16u
#define CONS32_COMPACT_NEXT_START(n) CONS32_COMPACT_PCM(n, 0x30u)
#define CONS32_COMPACT_NEXT_END(n) CONS32_COMPACT_PCM(n, 0x34u)
#define CONS32_COMPACT_NEXT_CURRENT(n) CONS32_COMPACT_PCM(n, 0x38u)
#define CONS32_COMPACT_SWAP(n) CONS32_COMPACT_PCM(n, 0x3Cu)
#define CONS32_COMPACT_DISARM 0u
#define CONS32_COMPACT_SWAP_ONCE 1u
#define CONS32_COMPACT_SWAP_LOOP 2u
#define CONS32_COMPACT_SWAP_SILENCE 3u

/* Two banks, n = 0 or 1. Each command is a header and an operand. */
#define CONS32_COMPACT_DMA(n, off) ((__device uint32_t *)(0xF005E100u + 128u * (n) + (off)))
#define CONS32_COMPACT_LIST(n) CONS32_COMPACT_DMA(n, 0x00u)
#define CONS32_COMPACT_PAIRS(n) CONS32_COMPACT_DMA(n, 0x04u)
#define CONS32_COMPACT_DESCRIPTORS(n) CONS32_COMPACT_DMA(n, 0x08u)
#define CONS32_COMPACT_COUNT(n) CONS32_COMPACT_DMA(n, 0x0Cu)
#define CONS32_COMPACT_COMMAND(n) CONS32_COMPACT_DMA(n, 0x24u)
#define CONS32_COMPACT_STATUS(n) CONS32_COMPACT_DMA(n, 0x28u)
#define CONS32_COMPACT_EVENTS(n) CONS32_COMPACT_DMA(n, 0x30u)
#define CONS32_COMPACT_ACK(n) CONS32_COMPACT_DMA(n, 0x34u)
#define CONS32_COMPACT_PC(n) CONS32_COMPACT_DMA(n, 0x38u)
#define CONS32_COMPACT_PROGRESS(n) CONS32_COMPACT_DMA(n, 0x3Cu)
#define CONS32_COMPACT_FAULT(n) CONS32_COMPACT_DMA(n, 0x40u)
#define CONS32_COMPACT_OP_END 0u
#define CONS32_COMPACT_OP_MOVE 1u
#define CONS32_COMPACT_OP_COPY 3u
#define CONS32_COMPACT_FIXED_SOURCE 0x100u
#define CONS32_COMPACT_FIXED_DESTINATION 0x200u
#define CONS32_COMPACT_OP_SIGNAL 5u
#define CONS32_COMPACT_OP_LOOP 6u
#define CONS32_COMPACT_OP_JUMP 7u

#endif
