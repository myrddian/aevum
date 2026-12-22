/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "snapshot.h"

#include "fetch.h"
#include "mmu.h"
#include "native_decode.h"

#define WORD_BYTES UINT32_C(4)
#define FULL_LANES UINT32_C(0xf)
#define LAST_DISPATCH UINT32_C(1023)

static bool zero_tail(const uint32_t *values, uint32_t from, uint32_t count)
{
    for (uint32_t i = from; i < count; i++) {
        if (values[i] != 0) {
            return false;
        }
    }
    return true;
}

static bool uses_own_bus(const Microinstruction *ins)
{
    return ins->mem != MEM_NONE || ins->m == M_RPOP ||
           (ins->dest_kind == DEST_M_SPACE && ins->dest == DEST_RPUSH);
}

/* The micro-PC, flags, fault, MIR and sequencer registers. */
static bool execution_consistent(const Cpu *cpu)
{
    const ExecutionState *exec = &cpu->exec;
    uint32_t phase = exec->phase;
    bool known = phase == AEVUM_FETCH || phase == AEVUM_EXECUTE || phase == AEVUM_HALTED ||
                 phase == AEVUM_FAULTED || phase == AEVUM_BUS_WAIT ||
                 phase == AEVUM_INTERRUPT_WAIT;
    bool faulted = phase == AEVUM_FAULTED;
    if (!known || exec->flags > (AEVUM_ZERO | AEVUM_NEGATIVE | AEVUM_CARRY) ||
        (faulted ? exec->fault < AEVUM_BAD_INSTRUCTION || exec->fault > AEVUM_MICRO_TRAP
                 : exec->fault != AEVUM_NO_FAULT)) {
        return false;
    }
    if (exec->pc >= AEVUM_CONTROL_WORDS || exec->return_depth > AEVUM_RETURN_WORDS ||
        exec->dispatch_index > LAST_DISPATCH || !exec->mir_valid) {
        return false;
    }
    /* A MIR is loaded from the store, and the store is writable only outside Execute. */
    if ((phase == AEVUM_EXECUTE || phase == AEVUM_BUS_WAIT || phase == AEVUM_INTERRUPT_WAIT) &&
        exec->mir != cpu->control[exec->pc]) {
        return false;
    }
    if (phase == AEVUM_HALTED && exec->mir != MICRO_HALT_WORD) {
        return false;
    }
    return !cpu->fetch.waiting || exec->decoded.seq == SEQ_NATIVE;
}

static bool interrupt_wait_consistent(const Cpu *cpu)
{
    if (cpu->exec.phase != AEVUM_INTERRUPT_WAIT) {
        return true;
    }
    return cpu->exec.mir == MICRO_WAIT_IRQ_WORD && cpu->exec.ie && cpu->fetch.native_mode &&
           cpu->fetch.queued == 0 && cpu->bus.command == AEVUM_BUS_IDLE &&
           cpu->stack.write_back == WRITE_BACK_PENDING;
}

static bool stack_consistent(const StackState *stack)
{
    if (stack->count > AEVUM_STACK_BUFFER_WORDS || stack->write_back > WRITE_BACK_DONE ||
        stack->write_back_floor > AEVUM_STACK_BUFFER_WORDS) {
        return false;
    }
    if (stack->private_operands) {
        return stack->write_back == WRITE_BACK_PENDING && stack->write_back_floor == 0 &&
               stack->ds_base == 0 && stack->ds_limit == 0;
    }
    if (stack->write_back == WRITE_BACK_PENDING) {
        return stack->write_back_floor == 0;
    }
    return stack->write_back != WRITE_BACK_ACTIVE || stack->write_back_floor < stack->count;
}

/* A poisoned word holds 1 for a bus ERROR, or a translation status 2-5 with the protected profile. */
static bool queue_consistent(const FetchState *fetch, uint32_t poison_limit)
{
    if (fetch->queued > AEVUM_PREFETCH_WORDS || fetch->native_mode > 1 || fetch->waiting > 1 ||
        !zero_tail(fetch->words, fetch->queued, AEVUM_PREFETCH_WORDS) ||
        !zero_tail(fetch->poisoned, fetch->queued, AEVUM_PREFETCH_WORDS)) {
        return false;
    }
    for (uint32_t i = 0; i < fetch->queued; i++) {
        if (fetch->poisoned[i] > poison_limit || (fetch->poisoned[i] && fetch->words[i] != 0)) {
            return false;
        }
    }
    return (fetch->native_mode && (fetch->npc & 1u) == 0) || fetch->queued == 0;
}

static bool admission_consistent(const Cpu *cpu)
{
    const FetchState *fetch = &cpu->fetch;
    bool operand_opcode = native_operand_opcode(fetch->ir);
    bool live_handler = cpu->exec.phase == AEVUM_EXECUTE || cpu->exec.phase == AEVUM_BUS_WAIT;

    if (fetch->operand_valid > 1 || (!fetch->operand_valid && fetch->operand != 0) ||
        (fetch->operand_valid && (!operand_opcode || !live_handler))) {
        return false;
    }
    if (fetch->length == 0) {
        return fetch->native_count == 0 && fetch->ir == 0 && fetch->ir_address == 0 &&
               !fetch->operand_valid;
    }
    return fetch->native_mode && fetch->ir <= NATIVE_LAST_OPCODE && (fetch->ir_address & 1u) == 0 &&
           (fetch->length == NATIVE_SLOT_BYTES ||
            (fetch->length == NATIVE_LONG_BYTES && operand_opcode));
}

static bool lanes_match(const Microinstruction *ins, const BusState *bus)
{
    uint32_t byte_lane = bus->lanes & (bus->lanes - 1u);
    switch (ins->mem) {
    case MEM_LOAD: return bus->command == AEVUM_BUS_READ && bus->lanes == FULL_LANES;
    case MEM_STORE: return bus->command == AEVUM_BUS_WRITE && bus->lanes == FULL_LANES;
    case MEM_LOADB:
        return bus->command == AEVUM_BUS_READ && bus->lanes == FULL_LANES &&
               (bus->address & 3u) == 0;
    case MEM_STOREB: {
        uint32_t lane = bus->lanes == 1 ? 0 : bus->lanes == 2 ? 1 : bus->lanes == 4 ? 2 : 3;
        return bus->command == AEVUM_BUS_WRITE && byte_lane == 0 && bus->lanes != 0 &&
               (bus->address & 3u) == 0 && (bus->data & ~(UINT32_C(0xff) << (8u * lane))) == 0;
    }
    default: return false;
    }
}

/* The transaction the MIR's own MEM, RPOP or RPUSH latches. */
static bool own_consistent(const Cpu *cpu)
{
    const Microinstruction *ins = &cpu->exec.decoded;
    const BusState *bus = &cpu->bus;
    uint32_t phase = cpu->exec.phase;
    if ((phase != AEVUM_EXECUTE && phase != AEVUM_BUS_WAIT) || !uses_own_bus(ins)) {
        return false;
    }
    if (ins->mem != MEM_NONE) {
        return lanes_match(ins, bus);
    }
    if (ins->m == M_RPOP) {
        return bus->command == AEVUM_BUS_READ && mmu_maps(cpu, true, cpu->stack.rsp, false, bus->address) &&
               bus->data == 0;
    }
    return bus->command == AEVUM_BUS_WRITE &&
           mmu_maps(cpu, true, cpu->stack.rsp - WORD_BYTES, true, bus->address);
}

static bool stack_transfer_consistent(const Cpu *cpu)
{
    const StackState *stack = &cpu->stack;
    const BusState *bus = &cpu->bus;
    uint32_t phase = cpu->exec.phase;
    if (phase != AEVUM_EXECUTE && phase != AEVUM_BUS_WAIT) {
        return false;
    }
    if (bus->purpose == BUS_FILL) {
        return stack->count < AEVUM_STACK_BUFFER_WORDS && bus->command == AEVUM_BUS_READ &&
               bus->address == stack->dsp + WORD_BYTES * stack->count;
    }
    return stack->count > 0 && bus->command == AEVUM_BUS_WRITE &&
           bus->address == stack->dsp + WORD_BYTES * (stack->count - 1) &&
           bus->data == stack->entries[stack_slot(stack, stack->count - 1)];
}

static bool prefetch_consistent(const Cpu *cpu)
{
    const FetchState *fetch = &cpu->fetch;
    return fetch->native_mode && (fetch->npc & 1u) == 0 && fetch->queued < AEVUM_PREFETCH_WORDS &&
           cpu->bus.command == AEVUM_BUS_READ &&
           mmu_maps(cpu, false, fetch_word_address(fetch, fetch->queued), false, cpu->bus.address);
}

static bool bus_consistent(const Cpu *cpu)
{
    const BusState *bus = &cpu->bus;
    uint32_t phase = cpu->exec.phase;
    if (bus->command == AEVUM_BUS_IDLE) {
        return bus->address == 0 && bus->data == 0 && bus->lanes == 0 && bus->waited == 0 &&
               bus->purpose == BUS_NONE && phase != AEVUM_BUS_WAIT;
    }
    if (bus->command > AEVUM_BUS_WRITE || bus->lanes == 0 || bus->lanes > FULL_LANES ||
        (bus->command == AEVUM_BUS_READ && (bus->data != 0 || bus->lanes != FULL_LANES)) ||
        phase == AEVUM_HALTED || phase == AEVUM_FAULTED) {
        return false;
    }
    switch (bus->purpose) {
    case BUS_OWN: return own_consistent(cpu);
    case BUS_FILL:
    case BUS_SPILL: return !cpu->stack.private_operands && stack_transfer_consistent(cpu);
    case BUS_PREFETCH: return bus->lanes == FULL_LANES && prefetch_consistent(cpu);
    case BUS_WALK: return mmu_walk_consistent(cpu);
    default: return false;
    }
}

bool snapshot_consistent(const Cpu *cpu)
{
    /* ABI v7: with native mode and FAULT_VECTOR set or user mode, a Memory_Error enters vector 7. */
    if (cpu->exec.phase == AEVUM_FAULTED && cpu->exec.fault == AEVUM_MEMORY_ERROR &&
        cpu->fetch.native_mode && (cpu->exec.fault_vector || mmu_user(cpu))) {
        return false;
    }
    /* NATIVE only waits in Fetch, at an even NPC. */
    if (cpu->fetch.waiting && (cpu->exec.phase != AEVUM_FETCH || !cpu->fetch.native_mode ||
                              (cpu->fetch.npc & 1u) != 0)) {
        return false;
    }
    /* Fetch has no stack transaction in flight, and only a prefetch or table read is latched. */
    if (cpu->exec.phase == AEVUM_FETCH && cpu->bus.command != AEVUM_BUS_IDLE &&
        cpu->bus.purpose != BUS_PREFETCH && cpu->bus.purpose != BUS_WALK) {
        return false;
    }
    return execution_consistent(cpu) && interrupt_wait_consistent(cpu) &&
           stack_consistent(&cpu->stack) && queue_consistent(&cpu->fetch, cpu->mmu.present ? MMU_BUS : 1) &&
           admission_consistent(cpu) && bus_consistent(cpu) && mmu_snapshot_consistent(cpu);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
