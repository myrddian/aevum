// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Vaevum_lockstep.h"
extern "C" {
#include "aevum.h"
}
#include <cstdio>
#include <cstdlib>

inline void edge(Vaevum_lockstep &dut)
{
    dut.clk = 0;
    dut.eval();
    dut.clk = 1;
    dut.eval();
    dut.clk = 0;
    dut.eval();
}

enum HostCommand { Run, Hold, ControlLow, ControlHigh, DispatchWrite, Snoop };

inline bool program_entry(Vaevum_lockstep &dut, uint32_t address, uint64_t value, bool control)
{
    dut.host_addr = address;
    if (control) {
        dut.host_command = ControlLow;
        dut.host_data = uint32_t(value);
        edge(dut);
    }
    dut.host_command = control ? ControlHigh : DispatchWrite;
    dut.host_data = control ? uint32_t(value >> 32) : uint32_t(value);
    dut.eval();
    bool accepted = dut.program_accepted;
    edge(dut);
    dut.host_command = Run;
    return accepted;
}

inline void load_stores(Vaevum_lockstep &dut, const uint64_t *words, const uint16_t *dispatch)
{
    dut.reset = 1;
    for (unsigned i = 0; i < AEVUM_CONTROL_WORDS; ++i) {
        if (!program_entry(dut, i, words[i], true)) std::abort();
    }
    for (unsigned i = 0; i < AEVUM_DISPATCH_WORDS; ++i) {
        if (!program_entry(dut, i, dispatch[i], false)) std::abort();
    }
    dut.reset = 0;
}

struct EdgeCheck {
    const char *test;
    uint64_t cycle;
    unsigned pc;
    void operator()(uint64_t actual, uint64_t expected, const char *signal, int index = -1) const
    {
        if (actual == expected) return;
        std::fprintf(stderr, "%s clock %llu uPC %u %s", test, (unsigned long long)cycle, pc, signal);
        if (index >= 0) std::fprintf(stderr, "[%d]", index);
        std::fprintf(stderr, " RTL=%llu C=%llu\n", (unsigned long long)actual, (unsigned long long)expected);
        std::exit(1);
    }
};

inline void check_state(const Vaevum_lockstep &dut, const void *cpu, EdgeCheck check)
{
    check(dut.pc, aevum_cpu_observe(cpu, AEVUM_MICRO_PC), "pc");
    check(dut.phase, aevum_cpu_observe(cpu, AEVUM_PHASE), "phase");
    check(dut.flags, aevum_cpu_observe(cpu, AEVUM_FLAGS), "flags");
    check(dut.clocks, aevum_cpu_observe(cpu, AEVUM_CLOCKS), "clocks");
    check(dut.fault, aevum_cpu_observe(cpu, AEVUM_FAULT), "fault");
    check(dut.mir, aevum_cpu_observe(cpu, AEVUM_INSTRUCTION), "mir");
    check(dut.a_operand, aevum_cpu_observe(cpu, AEVUM_A_OPERAND), "a_operand");
    check(dut.m_operand, aevum_cpu_observe(cpu, AEVUM_M_OPERAND), "m_operand");
    check(dut.last_dispatch, aevum_cpu_observe(cpu, AEVUM_DISPATCH_INDEX), "last_dispatch");
    check(dut.return_depth, aevum_cpu_observe(cpu, AEVUM_RETURN_DEPTH), "return_depth");
    check(dut.npc, aevum_cpu_observe(cpu, AEVUM_NPC), "npc");
    check(dut.ir, aevum_cpu_observe(cpu, AEVUM_IR), "ir");
    check(dut.dsp, aevum_cpu_observe(cpu, AEVUM_DSP), "dsp");
    check(dut.rsp, aevum_cpu_observe(cpu, AEVUM_RSP), "rsp");
    check(dut.tos, aevum_cpu_observe(cpu, AEVUM_TOS), "tos");
    check(dut.nos, aevum_cpu_observe(cpu, AEVUM_NOS), "nos");
    check(dut.buffered, aevum_cpu_observe(cpu, AEVUM_BUFFERED), "buffered");
    check(dut.queued, aevum_cpu_observe(cpu, AEVUM_PREFETCHED), "queued");
    check(dut.native_mode, aevum_cpu_observe(cpu, AEVUM_NATIVE_MODE), "native_mode");
    check(dut.native_count, aevum_cpu_observe(cpu, AEVUM_NATIVE_COUNT), "native_count");
    check(dut.ds_limit, aevum_cpu_observe(cpu, AEVUM_DS_LIMIT), "ds_limit");
    check(dut.ds_base, aevum_cpu_observe(cpu, AEVUM_DS_BASE), "ds_base");
    check(dut.rs_limit, aevum_cpu_observe(cpu, AEVUM_RS_LIMIT), "rs_limit");
    check(dut.rs_base, aevum_cpu_observe(cpu, AEVUM_RS_BASE), "rs_base");
    check(dut.ir_address, aevum_cpu_observe(cpu, AEVUM_IR_ADDRESS), "ir_address");
    check(dut.ie, aevum_cpu_observe(cpu, AEVUM_IE), "ie");
    check(dut.irq, aevum_cpu_observe(cpu, AEVUM_IRQ), "irq");
    check(dut.fault_address, aevum_cpu_observe(cpu, AEVUM_FAULT_ADDRESS), "fault_address");
    check(dut.fault_vector, aevum_cpu_observe(cpu, AEVUM_FAULT_VECTOR), "fault_vector");
    check(dut.fault_count, aevum_cpu_observe(cpu, AEVUM_FAULT_COUNT), "fault_count");
    check(dut.fault_first, aevum_cpu_observe(cpu, AEVUM_FAULT_FIRST), "fault_first");
    check(dut.fault_kind, aevum_cpu_observe(cpu, AEVUM_FAULT_KIND), "fault_kind");
    check(dut.fault_control, aevum_cpu_observe(cpu, AEVUM_FAULT_CONTROL), "fault_control");
    check(dut.fault_reply, aevum_cpu_observe(cpu, AEVUM_FAULT_REPLY), "fault_reply");
    check(dut.fault_cause, aevum_cpu_observe(cpu, AEVUM_FAULT_CAUSE), "fault_cause");
    check(dut.clock_high_latch, aevum_cpu_observe(cpu, AEVUM_CLOCK_HIGH_LATCH), "clock_high_latch");
    check(dut.native_length, aevum_cpu_observe(cpu, AEVUM_NATIVE_LENGTH), "native_length");
    check(dut.operand, aevum_cpu_observe(cpu, AEVUM_NATIVE_OPERAND), "operand");
    check(dut.operand_valid, aevum_cpu_observe(cpu, AEVUM_NATIVE_OPERAND_VALID), "operand_valid");
    check(dut.fault_pc, aevum_cpu_observe(cpu, AEVUM_FAULT_PC), "fault_pc");
}

inline void check_scratch(Vaevum_lockstep &dut, const void *cpu, EdgeCheck check)
{
    for (int bank = 0; bank <= 1; ++bank) {
        dut.debug_m = bank;
        for (int i = 0; i < (bank ? 16 : 256); ++i) {
            dut.debug_addr = i;
            dut.eval();
            if (bank == 0 && i < 64) {
                uint32_t expected = 0;
                aevum_cpu_stack_buffer(cpu, i, &expected);
                check(dut.debug_stack, expected, "stack slot", i);
            }
            check(dut.debug_data, aevum_cpu_read_scratch(cpu,
                  bank ? AEVUM_M : AEVUM_A, i), "scratch", i);
        }
    }
}
