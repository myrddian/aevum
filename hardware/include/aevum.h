/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_H
#define AEVUM_H

#include <stdbool.h>
#include <stdint.h>

#define AEVUM_ABI_VERSION UINT32_C(23)
#define AEVUM_CONTROL_WORDS UINT32_C(4096)
#define AEVUM_A_WORDS UINT32_C(256)
#define AEVUM_M_WORDS UINT32_C(16)
#define AEVUM_DISPATCH_WORDS UINT32_C(1024)
#define AEVUM_DISPATCH_UNSET UINT16_C(4096)
#define AEVUM_RETURN_WORDS UINT32_C(32)
#define AEVUM_STACK_BUFFER_WORDS UINT32_C(64)
#define AEVUM_PREFETCH_WORDS UINT32_C(2)
/* RAM is a whole number of AEVUM_RAM_UNIT_BYTES from AEVUM_RAM_BYTES, the default, up to
 * AEVUM_RAM_MAX_BYTES (spec/bus/memory-v5.md). */
#define AEVUM_RAM_BYTES UINT32_C(0x01000000)
#define AEVUM_RAM_MAX_BYTES UINT32_C(0x10000000)
#define AEVUM_RAM_UNIT_BYTES UINT32_C(0x00100000)
#define AEVUM_ROM_BYTES UINT32_C(0x00020000)
#define AEVUM_ROM_BASE UINT32_C(0xfffe0000)
#define AEVUM_BUS_READY (UINT64_C(1) << 32)
#define AEVUM_BUS_ERROR (UINT64_C(1) << 33)
/* Bus v8 lock certificate is the exact reply ERROR without READY or payload. */
#define AEVUM_BUS_LOCK_WAIT AEVUM_BUS_ERROR
#define AEVUM_BUS_REFUSED (UINT64_C(1) << 34)
#define AEVUM_BUS_REFUSAL_SHIFT UINT32_C(40)
#define AEVUM_BUS_REFUSAL_MASK UINT32_C(0xff)
#define AEVUM_FAULT_WRITE UINT32_C(0x100)

enum aevum_bus_profile { AEVUM_BUS_PROFILE_LEGACY, AEVUM_BUS_PROFILE_V5_1 };
enum aevum_refusal {
    AEVUM_REFUSAL_DIRECTION = 1,
    AEVUM_REFUSAL_WIDTH,
    AEVUM_REFUSAL_VALUE,
    AEVUM_REFUSAL_BUSY,
    AEVUM_REFUSAL_FULL,
    AEVUM_REFUSAL_LOCKED,
    AEVUM_REFUSAL_SEALED
};
/* CPU block v10 of spec/snapshots/format-v21.md: block v9, then 64 words of protected-profile
 * state (zero without the profile). Block v8 of format v19 added the bus contract, REFRESH_AGE and
 * six reserved words. */
#define AEVUM_CPU_SNAPSHOT_WORDS UINT32_C(6088)

enum aevum_bus_command { AEVUM_BUS_IDLE, AEVUM_BUS_READ, AEVUM_BUS_WRITE };

/* Values 1 and 5 are retired and never reported. */
enum aevum_phase {
    AEVUM_FETCH = 0,
    AEVUM_EXECUTE = 2,
    AEVUM_HALTED = 3,
    AEVUM_FAULTED = 4,
    AEVUM_BUS_WAIT = 6,
    AEVUM_INTERRUPT_WAIT = 7
};

enum aevum_signal {
    AEVUM_MICRO_PC,
    AEVUM_PHASE,
    AEVUM_FLAGS,
    AEVUM_CLOCKS,
    AEVUM_FAULT,
    AEVUM_INSTRUCTION,
    AEVUM_A_OPERAND,
    AEVUM_M_OPERAND,
    AEVUM_DISPATCH_INDEX,
    AEVUM_RETURN_DEPTH,
    AEVUM_NPC,
    AEVUM_IR,
    AEVUM_DSP,
    AEVUM_RSP,
    AEVUM_TOS,
    AEVUM_NOS,
    AEVUM_BUFFERED,
    AEVUM_PREFETCHED,
    AEVUM_NATIVE_MODE,
    AEVUM_NATIVE_COUNT,
    AEVUM_DS_LIMIT,
    AEVUM_DS_BASE,
    AEVUM_RS_LIMIT,
    AEVUM_RS_BASE,
    AEVUM_IR_ADDRESS,
    AEVUM_IE,
    AEVUM_IRQ,
    AEVUM_FAULT_ADDRESS,
    AEVUM_FAULT_VECTOR,
    AEVUM_BUS_PROFILE,
    AEVUM_FAULT_COUNT,
    AEVUM_FAULT_FIRST,
    AEVUM_FAULT_KIND,
    AEVUM_FAULT_CONTROL,
    AEVUM_FAULT_REPLY,
    AEVUM_FAULT_CAUSE,
    AEVUM_CLOCK_HIGH_LATCH,
    AEVUM_NATIVE_LENGTH,
    AEVUM_NATIVE_OPERAND,
    AEVUM_NATIVE_OPERAND_VALID,
    AEVUM_FAULT_PC,
    /* Host observation only (ABI v18): not architectural, not in snapshots, zeroed by reset. */
    AEVUM_IDLE_EDGES,
    AEVUM_IDLE_PREFETCH_EDGES,
    AEVUM_IDLE_EMPTY_EDGES,
    /* ABI v22. The first two are architectural; the counts are host-only and zeroed by reset. */
    AEVUM_BUS_CONTRACT,
    AEVUM_REFRESH_AGE,
    AEVUM_REFRESH_EDGES,
    AEVUM_REFRESH_STALL_EDGES,
    /* ABI v23, the protected profile (spec/abi/c-odin-v23.md). MMU_FRAMES is configuration, zero
     * without the profile. The next seven are architectural. WALK_READS counts page-table reads
     * since reset for the host only. */
    AEVUM_MMU_FRAMES,
    AEVUM_USER_MODE,
    AEVUM_MMU_ROOT,
    AEVUM_MMU_CTRL,
    AEVUM_MMU_STATUS,
    AEVUM_MMU_VA,
    AEVUM_MMU_PC,
    AEVUM_MMU_NEXT,
    AEVUM_MMU_WALK_READS
};

enum aevum_event { AEVUM_IDLE, AEVUM_ADVANCED, AEVUM_RETIRED, AEVUM_TRAPPED };

enum aevum_fault {
    AEVUM_NO_FAULT,
    AEVUM_BAD_INSTRUCTION,
    AEVUM_PC_OVERFLOW,
    AEVUM_DISPATCH_OVERFLOW,
    AEVUM_DISPATCH_MISSING,
    AEVUM_RETURN_OVERFLOW,
    AEVUM_RETURN_UNDERFLOW,
    AEVUM_MEMORY_ERROR,
    AEVUM_MICRO_TRAP
};

enum aevum_flag { AEVUM_ZERO = 1, AEVUM_NEGATIVE = 2, AEVUM_CARRY = 4 };

enum aevum_bank { AEVUM_A, AEVUM_M };

uint32_t aevum_cpu_abi_version(void);
uint32_t aevum_cpu_size(void);
uint32_t aevum_cpu_alignment(void);

/* The caller supplies aligned storage of at least aevum_cpu_size() bytes. */
void aevum_cpu_init(void *state);
/* Selects the bus contract: 8 (the init default) or 9, which sets SYSTEM_FEATURES bit 3 and
 * belongs with a Graphics V2 machine. Returns 1, or 0 for any other value and changes nothing.
 * Reset and program load preserve it. */
uint32_t aevum_cpu_configure(void *state, uint32_t bus_contract);
/* ABI v23. Selects the protected profile of the split native CPU for a machine with ram_bytes of
 * main RAM, or removes it with 0. It accepts the stack-v6-mmu context words and adds privilege,
 * the TLBs and the page walker (fpga/processor/split/mmu.md). Returns 1, or 0 for an invalid RAM
 * size or, on removal, a loaded store that needs the profile. Resets the MMU state. Reset and
 * program load keep the selection. */
uint32_t aevum_cpu_configure_mmu(void *state, uint32_t ram_bytes);
/* Warm reset clears execution state and preserves both stores. */
void aevum_cpu_reset(void *state);
uint32_t aevum_cpu_tick(void *state);
/* Tick with the sampled bus response. Bits 31:0 carry read data. */
uint32_t aevum_cpu_tick_bus(void *state, uint64_t response);
/* Sets the IRQ sample before an edge: zero clears it, any other level sets it. */
void aevum_cpu_set_irq(void *state, uint32_t level);
/* Returns the command and fills the outputs, which are zero when idle. */
uint32_t aevum_cpu_bus_request(const void *state, uint32_t *address, uint32_t *data,
                                uint32_t *lanes, uint32_t *waited);
/* Notify the CPU after a host write to a validated non-wrapping range of guest RAM. */
void aevum_cpu_snoop_ram_write(void *state, uint32_t address, uint32_t length);
/* Evaluate and commit the memory side of one edge. Buffers are caller-owned, and ram holds
 * ram_bytes bytes, a RAM size the bus accepts. */
uint64_t aevum_memory_cycle(uint8_t *ram, const uint8_t *rom, uint32_t ram_bytes, uint32_t command,
                             uint32_t address, uint32_t data, uint32_t lanes, uint32_t waited);
/* Both buffers hold AEVUM_CPU_SNAPSHOT_WORDS entries and do not alias CPU state. */
void aevum_cpu_save(const void *state, uint64_t *words);
uint32_t aevum_cpu_restore(void *state, const uint64_t *words);

/* A successful replacement resets execution. Invalid images leave all state unchanged.
 * The non-overlapping input arrays must have AEVUM_CONTROL_WORDS and AEVUM_DISPATCH_WORDS
 * entries.
 */
uint32_t aevum_cpu_load_program(void *state, const uint64_t *control, const uint16_t *dispatch);
/* Load the C32U v4 compact control store with 64 private operands. */
uint32_t aevum_cpu_load_private_program(void *state, const uint64_t *control, const uint16_t *dispatch);
/* Compatibility entry point for the sole CPU profile AEVUM_BUS_PROFILE_V5_1. */
uint32_t aevum_cpu_load_program_profile(void *state, const uint64_t *control,
                                        const uint16_t *dispatch, uint32_t profile);
/* Returns one on success and zero on an invalid word, address or phase. */
uint32_t aevum_cpu_write_control(void *state, uint32_t address, uint64_t word);
uint32_t aevum_cpu_write_dispatch(void *state, uint32_t address, uint32_t target);
/* Observations with an invalid selector or address return zero. */
uint64_t aevum_cpu_read_control(const void *state, uint32_t address);
uint32_t aevum_cpu_read_dispatch(const void *state, uint32_t address);
uint32_t aevum_cpu_read_scratch(const void *state, uint32_t bank, uint32_t address);
uint64_t aevum_cpu_observe(const void *state, uint32_t signal);
/* On-chip data stack entry index (0 is TOS). False, with *value zero, at or past the depth on
 * chip. Deeper entries are in host RAM at their home addresses. */
bool aevum_cpu_stack_buffer(const void *state, uint32_t index, uint32_t *value);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
