// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef AEVUM_COMPACT_H
#define AEVUM_COMPACT_H

#include <aevum.h>
#include <aevum_gfx2.h>

/* Read features only after the IRQ bit 8 probe. Other V2 machines retain
 * the legacy voice layout. STATUS is absent on V1 machines. The compact
 * profile reads 24: Graphics V2 and the I/O adapter, without system copies. */
#define AEVUM_COMPACT_PROFILE(features) \
    ((features) == 24u && (*AEVUM_GFX2_STATUS & AEVUM_GFX2_INLINE_CP) != 0)

/* Only for spec/devices/mister-compact-v2.md. The global SOUND_* and synth
 * registers are shared. The reference CHANNEL_LENGTH and loop fields are not. */
#define AEVUM_COMPACT_SAMPLE_BYTES 4194304u
#define AEVUM_COMPACT_VOICES 12u
#define AEVUM_COMPACT_RAMP_STATUS ((__device uint32_t *)0xF005B01Cu)
#define AEVUM_COMPACT_PCM(n, off) ((__device uint32_t *)(0xF005B100u + 64u * (n) + (off)))

/* Pointers count sample points, END is inclusive. Stop before setting them. */
#define AEVUM_COMPACT_START(n) AEVUM_COMPACT_PCM(n, 0x00u)
#define AEVUM_COMPACT_END(n) AEVUM_COMPACT_PCM(n, 0x04u)
#define AEVUM_COMPACT_CURRENT(n) AEVUM_COMPACT_PCM(n, 0x08u)
#define AEVUM_COMPACT_RATE(n) AEVUM_COMPACT_PCM(n, 0x10u)
#define AEVUM_COMPACT_VOLUME(n) AEVUM_COMPACT_PCM(n, 0x14u)
#define AEVUM_COMPACT_PAN(n) AEVUM_COMPACT_PCM(n, 0x18u)
#define AEVUM_COMPACT_CONTROL(n) AEVUM_COMPACT_PCM(n, 0x1Cu)
/* Bits 0..3 retain CHANNEL_PLAY, CHANNEL_16_BIT, CHANNEL_IRQ and CHANNEL_FILTER. */
#define AEVUM_COMPACT_INTERPOLATE (1u << 4)
#define AEVUM_COMPACT_PING_PONG (1u << 5)
#define AEVUM_COMPACT_LOOP (1u << 6)

#define AEVUM_COMPACT_RAMP(n) AEVUM_COMPACT_PCM(n, 0x24u)
#define AEVUM_COMPACT_RAMP_CONTROL(n) AEVUM_COMPACT_PCM(n, 0x28u)
#define AEVUM_COMPACT_PHASE(n) ((const __device uint32_t *)AEVUM_COMPACT_PCM(n, 0x2Cu))
#define AEVUM_COMPACT_RAMP_ENABLE 1u
#define AEVUM_COMPACT_RAMP_DOWN 2u
#define AEVUM_COMPACT_RAMP_REPEAT 4u
#define AEVUM_COMPACT_RAMP_BOUNCE 8u
#define AEVUM_COMPACT_RAMP_IRQ 16u
#define AEVUM_COMPACT_NEXT_START(n) AEVUM_COMPACT_PCM(n, 0x30u)
#define AEVUM_COMPACT_NEXT_END(n) AEVUM_COMPACT_PCM(n, 0x34u)
#define AEVUM_COMPACT_NEXT_CURRENT(n) AEVUM_COMPACT_PCM(n, 0x38u)
#define AEVUM_COMPACT_SWAP(n) AEVUM_COMPACT_PCM(n, 0x3Cu)
#define AEVUM_COMPACT_DISARM 0u
#define AEVUM_COMPACT_SWAP_ONCE 1u
#define AEVUM_COMPACT_SWAP_LOOP 2u
#define AEVUM_COMPACT_SWAP_SILENCE 3u

/* Two banks, n = 0 or 1. Each command is a header and an operand. */
#define AEVUM_COMPACT_DMA(n, off) ((__device uint32_t *)(0xF005E100u + 128u * (n) + (off)))
#define AEVUM_COMPACT_LIST(n) AEVUM_COMPACT_DMA(n, 0x00u)
#define AEVUM_COMPACT_PAIRS(n) AEVUM_COMPACT_DMA(n, 0x04u)
#define AEVUM_COMPACT_DESCRIPTORS(n) AEVUM_COMPACT_DMA(n, 0x08u)
#define AEVUM_COMPACT_COUNT(n) AEVUM_COMPACT_DMA(n, 0x0Cu)
#define AEVUM_COMPACT_COMMAND(n) AEVUM_COMPACT_DMA(n, 0x24u)
#define AEVUM_COMPACT_STATUS(n) AEVUM_COMPACT_DMA(n, 0x28u)
#define AEVUM_COMPACT_EVENTS(n) AEVUM_COMPACT_DMA(n, 0x30u)
#define AEVUM_COMPACT_ACK(n) AEVUM_COMPACT_DMA(n, 0x34u)
#define AEVUM_COMPACT_PC(n) AEVUM_COMPACT_DMA(n, 0x38u)
#define AEVUM_COMPACT_PROGRESS(n) AEVUM_COMPACT_DMA(n, 0x3Cu)
#define AEVUM_COMPACT_FAULT(n) AEVUM_COMPACT_DMA(n, 0x40u)
#define AEVUM_COMPACT_OP_END 0u
#define AEVUM_COMPACT_OP_MOVE 1u
#define AEVUM_COMPACT_OP_COPY 3u
#define AEVUM_COMPACT_FIXED_SOURCE 0x100u
#define AEVUM_COMPACT_FIXED_DESTINATION 0x200u
#define AEVUM_COMPACT_OP_SIGNAL 5u
#define AEVUM_COMPACT_OP_LOOP 6u
#define AEVUM_COMPACT_OP_JUMP 7u

#endif
