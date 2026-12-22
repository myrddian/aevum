/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "cpu_state.h"

#include "bus_idle.h"
#include "fetch.h"
#include "mmu.h"

uint32_t aevum_cpu_abi_version(void)
{
    return AEVUM_ABI_VERSION;
}
uint32_t aevum_cpu_size(void)
{
    return (uint32_t)sizeof(Cpu);
}
uint32_t aevum_cpu_alignment(void)
{
    return (uint32_t)_Alignof(Cpu);
}

void aevum_cpu_init(void *state)
{
    Cpu *cpu = state;
    Microinstruction halt = {0};
    (void)aevum_decode(MICRO_HALT_WORD, &halt);
    for (uint32_t address = 0; address < AEVUM_CONTROL_WORDS; address++) {
        cpu->control[address] = MICRO_HALT_WORD;
        cpu->decoded_control[address] = halt;
    }
    for (uint32_t address = 0; address < AEVUM_DISPATCH_WORDS; address++) {
        cpu->dispatch[address] = AEVUM_DISPATCH_UNSET;
    }
    cpu->stack.private_operands = false;
    cpu->bus_contract_9 = false;
    cpu->mmu = (MmuState){0};
    aevum_cpu_reset(cpu);
}

uint32_t aevum_cpu_configure(void *state, uint32_t bus_contract)
{
    Cpu *cpu = state;
    if (bus_contract != 8 && bus_contract != 9) {
        return 0;
    }
    bool contract_9 = bus_contract == 9;
    /* REFRESH_AGE is 0 under contract 8 and starts from 0 under a new contract 9. */
    if (contract_9 != cpu->bus_contract_9) {
        cpu->refresh_age = 0;
    }
    cpu->bus_contract_9 = contract_9;
    return 1;
}

void aevum_cpu_reset(void *state)
{
    Cpu *cpu = state;
    cpu->exec = (ExecutionState){.phase = AEVUM_FETCH, .fault_control = 1};
    cpu->stack = (StackState){.private_operands = cpu->stack.private_operands};
    cpu->fetch = (FetchState){0};
    cpu->bus = (BusState){0};
    cpu->idle = (BusIdleCounters){0};
    cpu->list = (ListEngine){0};
    cpu->list_bus = (ListBus){0};
    cpu->refresh_age = 0;
    cpu->refresh_edges = 0;
    cpu->refresh_stall_edges = 0;
    cpu->refresh_forcing = false;
    cpu->refresh_denied = false;
    mmu_reset(cpu);
}

/* Every stored word must stay valid under the profile being selected. */
static bool store_valid(const Cpu *cpu, bool mmu)
{
    Microinstruction decoded;
    for (uint32_t address = 0; address < AEVUM_CONTROL_WORDS; address++) {
        if (!decode_profile(cpu->control[address], &decoded, cpu->stack.private_operands, mmu)) {
            return false;
        }
    }
    return true;
}

uint32_t aevum_cpu_configure_mmu(void *state, uint32_t ram_bytes)
{
    Cpu *cpu = state;
    bool present = ram_bytes != 0;
    if ((present && (ram_bytes % AEVUM_RAM_UNIT_BYTES != 0 || ram_bytes < AEVUM_RAM_BYTES ||
                     ram_bytes > AEVUM_RAM_MAX_BYTES)) ||
        (!present && !store_valid(cpu, false))) {
        return 0;
    }
    cpu->mmu.present = present;
    cpu->mmu.frame_limit = ram_bytes >> MMU_PAGE_SHIFT;
    mmu_reset(cpu);
    return 1;
}

static uint32_t load_control_store(Cpu *cpu, const uint64_t *control,
                                   const uint16_t *dispatch, bool private_operands)
{
    Microinstruction decoded;
    for (uint32_t address = 0; address < AEVUM_CONTROL_WORDS; address++) {
        if (!decode_profile(control[address], &decoded, private_operands, cpu->mmu.present)) {
            return 0;
        }
    }
    for (uint32_t address = 0; address < AEVUM_DISPATCH_WORDS; address++) {
        if (dispatch[address] > AEVUM_DISPATCH_UNSET) {
            return 0;
        }
    }
    for (uint32_t address = 0; address < AEVUM_CONTROL_WORDS; address++) {
        cpu->control[address] = control[address];
        (void)decode_profile(control[address], &cpu->decoded_control[address], private_operands,
                             cpu->mmu.present);
    }
    for (uint32_t address = 0; address < AEVUM_DISPATCH_WORDS; address++) {
        cpu->dispatch[address] = dispatch[address];
    }
    cpu->stack.private_operands = private_operands;
    aevum_cpu_reset(cpu);
    return 1;
}

uint32_t aevum_cpu_load_private_program(void *state, const uint64_t *control, const uint16_t *dispatch)
{
    return load_control_store(state, control, dispatch, true);
}

uint32_t aevum_cpu_load_program_profile(void *state, const uint64_t *control,
                                        const uint16_t *dispatch, uint32_t profile)
{
    return profile == AEVUM_BUS_PROFILE_V5_1 && load_control_store(state, control, dispatch, false);
}

uint32_t aevum_cpu_load_program(void *state, const uint64_t *control, const uint16_t *dispatch)
{
    return aevum_cpu_load_program_profile(state, control, dispatch, AEVUM_BUS_PROFILE_V5_1);
}

/* Stores change only in Fetch with no NATIVE wait, Halted or Faulted. */
static bool can_write_store(const Cpu *cpu)
{
    uint32_t phase = cpu->exec.phase;
    return (phase == AEVUM_FETCH && !cpu->fetch.waiting) || phase == AEVUM_HALTED ||
           phase == AEVUM_FAULTED;
}

uint32_t aevum_cpu_write_control(void *state, uint32_t address, uint64_t word)
{
    Cpu *cpu = state;
    Microinstruction decoded;
    if (address >= AEVUM_CONTROL_WORDS || !can_write_store(cpu) ||
        !decode_cpu(cpu, word, &decoded)) {
        return 0;
    }
    cpu->control[address] = word;
    cpu->decoded_control[address] = decoded;
    return 1;
}

uint32_t aevum_cpu_write_dispatch(void *state, uint32_t address, uint32_t target)
{
    Cpu *cpu = state;
    if (address >= AEVUM_DISPATCH_WORDS || target > AEVUM_DISPATCH_UNSET ||
        !can_write_store(cpu)) {
        return 0;
    }
    cpu->dispatch[address] = (uint16_t)target;
    return 1;
}

uint64_t aevum_cpu_read_control(const void *state, uint32_t address)
{
    const Cpu *cpu = state;
    return address < AEVUM_CONTROL_WORDS ? cpu->control[address] : 0;
}

uint32_t aevum_cpu_read_dispatch(const void *state, uint32_t address)
{
    const Cpu *cpu = state;
    return address < AEVUM_DISPATCH_WORDS ? cpu->dispatch[address] : 0;
}

uint32_t aevum_cpu_read_scratch(const void *state, uint32_t bank, uint32_t address)
{
    const Cpu *cpu = state;
    if (bank == AEVUM_A && address < AEVUM_A_WORDS) {
        return cpu->exec.a[address];
    }
    if (bank == AEVUM_M && address < AEVUM_M_WORDS) {
        return cpu->exec.m[address];
    }
    return 0;
}

static uint32_t stack_entry(const Cpu *cpu, uint32_t index)
{
    return index < cpu->stack.count ? cpu->stack.entries[stack_slot(&cpu->stack, index)] : 0;
}

uint64_t aevum_cpu_observe(const void *state, uint32_t signal)
{
    const Cpu *cpu = state;
    const ExecutionState *exec = &cpu->exec;
    switch (signal) {
    case AEVUM_MICRO_PC: return exec->pc;
    case AEVUM_PHASE: return exec->phase;
    case AEVUM_FLAGS: return exec->flags;
    case AEVUM_CLOCKS: return exec->clocks;
    case AEVUM_FAULT: return exec->fault;
    case AEVUM_INSTRUCTION: return exec->mir;
    case AEVUM_A_OPERAND: return exec->a_operand;
    case AEVUM_M_OPERAND: return exec->m_operand;
    case AEVUM_DISPATCH_INDEX: return exec->dispatch_index;
    case AEVUM_RETURN_DEPTH: return exec->return_depth;
    case AEVUM_NPC: return cpu->fetch.npc;
    case AEVUM_IR: return cpu->fetch.ir;
    case AEVUM_DSP: return cpu->stack.dsp;
    case AEVUM_RSP: return cpu->stack.rsp;
    case AEVUM_TOS: return stack_entry(cpu, 0);
    case AEVUM_NOS: return stack_entry(cpu, 1);
    case AEVUM_BUFFERED: return cpu->stack.count;
    case AEVUM_PREFETCHED: return cpu->fetch.queued;
    case AEVUM_NATIVE_MODE: return cpu->fetch.native_mode;
    case AEVUM_NATIVE_COUNT: return cpu->fetch.native_count;
    /* C32U v4 tracks RAM frame bounds in A14 and A15. The old stack
     * limit latches stay zero in private operand mode. */
    case AEVUM_DS_LIMIT: return cpu->stack.private_operands ? exec->a[14] : cpu->stack.ds_limit;
    case AEVUM_DS_BASE: return cpu->stack.private_operands ? exec->a[15] : cpu->stack.ds_base;
    case AEVUM_RS_LIMIT: return cpu->stack.rs_limit;
    case AEVUM_RS_BASE: return cpu->stack.rs_base;
    case AEVUM_IR_ADDRESS: return cpu->fetch.ir_address;
    case AEVUM_IE: return exec->ie;
    case AEVUM_IRQ: return exec->irq;
    case AEVUM_FAULT_ADDRESS: return exec->fault_address;
    case AEVUM_FAULT_VECTOR: return exec->fault_vector;
    case AEVUM_BUS_PROFILE: return AEVUM_BUS_PROFILE_V5_1;
    case AEVUM_FAULT_COUNT: return exec->fault_count;
    case AEVUM_FAULT_FIRST: return exec->fault_first;
    case AEVUM_FAULT_KIND: return exec->fault_kind;
    case AEVUM_FAULT_CONTROL: return exec->fault_control;
    case AEVUM_FAULT_REPLY: return exec->fault_reply;
    case AEVUM_FAULT_CAUSE: return exec->fault_cause;
    case AEVUM_CLOCK_HIGH_LATCH: return exec->clock_high_latch;
    case AEVUM_NATIVE_LENGTH: return cpu->fetch.length;
    case AEVUM_NATIVE_OPERAND: return cpu->fetch.operand;
    case AEVUM_NATIVE_OPERAND_VALID: return cpu->fetch.operand_valid;
    case AEVUM_FAULT_PC: return exec->fault_pc;
    case AEVUM_IDLE_EDGES: return cpu->idle.prefetch + cpu->idle.empty;
    case AEVUM_IDLE_PREFETCH_EDGES: return cpu->idle.prefetch;
    case AEVUM_IDLE_EMPTY_EDGES: return cpu->idle.empty;
    case AEVUM_BUS_CONTRACT: return cpu->bus_contract_9 ? 9 : 8;
    case AEVUM_REFRESH_AGE: return cpu->refresh_age;
    case AEVUM_REFRESH_EDGES: return cpu->refresh_edges;
    case AEVUM_REFRESH_STALL_EDGES: return cpu->refresh_stall_edges;
    default: return mmu_observe(cpu, signal);
    }
}

uint32_t aevum_cpu_tick_bus(void *state, uint64_t response)
{
    return bus_idle_edge(state, response);
}

void aevum_cpu_set_irq(void *state, uint32_t level)
{
    Cpu *cpu = state;
    cpu->exec.irq = level != 0;
}

uint32_t aevum_cpu_tick(void *state)
{
    return aevum_cpu_tick_bus(state, AEVUM_BUS_READY | AEVUM_BUS_ERROR);
}

bool aevum_cpu_stack_buffer(const void *state, uint32_t index, uint32_t *value)
{
    const Cpu *cpu = state;
    *value = stack_entry(cpu, index);
    return index < cpu->stack.count;
}

void aevum_cpu_snoop_ram_write(void *state, uint32_t address, uint32_t length)
{
    Cpu *cpu = state;
    fetch_snoop_write(cpu, address, length);
    if (cpu->exec.phase == AEVUM_BUS_WAIT && cpu->bus.command == AEVUM_BUS_IDLE) {
        cpu->exec.phase = AEVUM_EXECUTE;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
