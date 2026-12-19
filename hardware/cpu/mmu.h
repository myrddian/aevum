/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_MMU_H
#define CONS32_MMU_H

#include "cpu_state.h"

/*
 * The protected CPU profile: privilege, the two TLBs, the page walker and the user trap record of
 * fpga/processor/split/mmu.md, mirroring fpga/processor/compact/cons32_mmu.sv and the user exits of
 * cons32_cpu.sv and cons32_fetch.sv. mmu.c owns lookup, control and exits, mmu_walk.c the walker
 * and mmu_snapshot.c the snapshot words. Every entry point is a no-op or reports supervisor
 * behaviour on a CPU without the profile, so the standard stack-v6 path is unchanged.
 */

enum mmu_status { MMU_OK, MMU_MISS, MMU_ABSENT, MMU_DENIED, MMU_RANGE, MMU_BUS };
enum mmu_selector {
    MMU_CTX_ROOT = 24,
    MMU_CTX_STATUS,
    MMU_CTX_VA,
    MMU_CTX_PC,
    MMU_CTX_NEXT,
    MMU_CTX_CTRL
};
enum mmu_walk_state { WALK_IDLE, WALK_DIRECTORY, WALK_LEAF };

/* Status bit 7 marks a user exit, bit 4 a frontend event and bit 3 a data write. */
#define MMU_EXIT UINT32_C(0x80)
#define MMU_EXIT_FETCH UINT32_C(0x10)
#define MMU_EXIT_WRITE UINT32_C(0x08)
/* The low three status bits beyond the translation results. */
#define MMU_REASON_PRIVILEGE UINT32_C(6)
#define MMU_REASON_INTERRUPT UINT32_C(7)
#define MMU_PAGE_SHIFT UINT32_C(12)
#define MMU_EXIT_VECTOR UINT32_C(7)

static inline bool mmu_user(const Cpu *cpu)
{
    return cpu->mmu.user_mode != 0;
}

/* Decodes a control word under the CPU's operand ABI and profile (microinstruction.c). */
bool decode_cpu(const Cpu *cpu, uint64_t word, Microinstruction *out);

/* The ABI v23 signals of cons32_cpu_observe, and zero for any other signal. */
uint64_t mmu_observe(const Cpu *cpu, uint32_t signal);

/* Resets the architectural MMU state and keeps the profile configuration. */
void mmu_reset(Cpu *cpu);
/* Discards both TLBs. */
void mmu_invalidate(Cpu *cpu);

/*
 * Translates a virtual byte address for the code (data false) or data TLB. A supervisor lookup
 * is MMU_OK with the address unchanged. A user lookup returns MMU_OK with *physical set, MMU_MISS
 * or a fault status 2-5. Write permission is checked on every data lookup.
 */
uint32_t mmu_translate(const Cpu *cpu, bool data, uint32_t va, bool write, uint32_t *physical);
/* Whether a supervisor fetch may read address: main RAM or ROM (cons32_fetch.sv executable). */
bool mmu_fetchable(const Cpu *cpu, uint32_t address);

/* Selectors 24-29 read through CTX in supervisor mode. Other reads keep their legacy value. */
bool mmu_reads_context(const Cpu *cpu, uint32_t selector);
uint32_t mmu_context_read(const Cpu *cpu, uint32_t selector);
/* A retiring CTX write to selector 24, 25 or 29. Ignored in user mode, as cons32_cpu.sv does. */
void mmu_context_write(Cpu *cpu, uint32_t selector, uint32_t value);
/* ENTER with CTRL ENABLE clear stops the machine with TRAP (cons32_cpu.sv retire_fault 8). */
bool mmu_enter_disarmed(const Cpu *cpu, const Microinstruction *ins);

/* The virtual address of the microword's own data access, before the edge. */
uint32_t mmu_data_va(const Cpu *cpu, const Microinstruction *ins);
bool mmu_data_write(const Microinstruction *ins);

/*
 * User exits. Each leaves user mode, records ROOT-independent trap state, clears IE, cancels the
 * walk and flushes fetch. mmu_data_exit handles a Memory_Error of the MIR's own access and
 * sets FAULT_ADDRESS and FAULT_PC like vector 7. mmu_fetch_exit is a dispatch-time event with a
 * reason 2-7 at fault address va and returns the vector. mmu_trap_exit is a software trap (the
 * FAULT_VECTOR clear) or a stack vector of the MIR.
 */
void mmu_data_exit(Cpu *cpu, const Microinstruction *ins, bool bus_error);
uint32_t mmu_fetch_exit(Cpu *cpu, uint32_t reason, uint32_t va);
void mmu_trap_exit(Cpu *cpu, const Microinstruction *ins);
/* A retiring FAULT_VECTOR write: clearing it in user mode is the software trap exit. */
void mmu_fault_vector_written(Cpu *cpu, const Microinstruction *ins, uint32_t value);
/* Opcodes user mode may not dispatch (cons32_fetch.sv restricted). */
bool mmu_restricted(uint32_t opcode);

/* mmu_fetch.c. The exit reason of a poisoned queue word: 1 is a bus ERROR, 2-5 a translation. */
uint32_t mmu_poison_reason(uint32_t poisoned);
/* The reason for an odd or poisoned head: its poison, a cached code fault, or 3. */
uint32_t mmu_head_reason(const Cpu *cpu);
/* The reason for a slot that is not an instruction: 6 when its opcode is restricted, else 3. */
uint32_t mmu_slot_reason(uint32_t slot);
/* Translates the next prefetch address with the profile present. False when no read is to be
 * latched: the word was poisoned, a code walk was started or the next page is not yet needed. */
bool mmu_prefetch_translate(Cpu *cpu, uint32_t *address);

/* mmu_walk.c. Starts a walk for va when the walker is idle. */
void mmu_walk_start(Cpu *cpu, bool data, uint32_t va);
/* Latches the wanted table read on a free bus. True when the bus holds a walk read afterwards. */
bool mmu_walk_latch(Cpu *cpu);
/* An ended BUS_WALK read: continue to the leaf or install the result. */
void mmu_walk_reply(Cpu *cpu, bool error, uint32_t data);
/* Drops the walk and a latched read. Code-only cancellation follows a fetch redirect. */
void mmu_walk_cancel(Cpu *cpu);
void mmu_walk_cancel_code(Cpu *cpu);
/* The result status of a table word at the current walk level (cons32_mmu.sv result). */
uint32_t mmu_walk_result(const MmuState *mmu, bool error, uint32_t data);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
