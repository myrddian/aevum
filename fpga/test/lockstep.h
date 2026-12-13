// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Vcons32_lockstep.h"
extern "C" {
#include "cons32.h"
}
#include <cstdio>
#include <cstdlib>

inline void edge(Vcons32_lockstep &dut)
{
    dut.clk = 0;
    dut.eval();
    dut.clk = 1;
    dut.eval();
    dut.clk = 0;
    dut.eval();
}

enum HostCommand { Run, Hold, ControlLow, ControlHigh, DispatchWrite, Snoop };

inline bool program_entry(Vcons32_lockstep &dut, uint32_t address, uint64_t value, bool control)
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

inline void load_stores(Vcons32_lockstep &dut, const uint64_t *words, const uint16_t *dispatch)
{
    dut.reset = 1;
    for (unsigned i = 0; i < CONS32_CONTROL_WORDS; ++i) {
        if (!program_entry(dut, i, words[i], true)) std::abort();
    }
    for (unsigned i = 0; i < CONS32_DISPATCH_WORDS; ++i) {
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

inline void check_state(const Vcons32_lockstep &dut, const void *cpu, EdgeCheck check)
{
    check(dut.pc, cons32_cpu_observe(cpu, CONS32_MICRO_PC), "pc");
    check(dut.phase, cons32_cpu_observe(cpu, CONS32_PHASE), "phase");
    check(dut.flags, cons32_cpu_observe(cpu, CONS32_FLAGS), "flags");
    check(dut.clocks, cons32_cpu_observe(cpu, CONS32_CLOCKS), "clocks");
    check(dut.fault, cons32_cpu_observe(cpu, CONS32_FAULT), "fault");
    check(dut.mir, cons32_cpu_observe(cpu, CONS32_INSTRUCTION), "mir");
    check(dut.a_operand, cons32_cpu_observe(cpu, CONS32_A_OPERAND), "a_operand");
    check(dut.m_operand, cons32_cpu_observe(cpu, CONS32_M_OPERAND), "m_operand");
    check(dut.last_dispatch, cons32_cpu_observe(cpu, CONS32_DISPATCH_INDEX), "last_dispatch");
    check(dut.return_depth, cons32_cpu_observe(cpu, CONS32_RETURN_DEPTH), "return_depth");
    check(dut.npc, cons32_cpu_observe(cpu, CONS32_NPC), "npc");
    check(dut.ir, cons32_cpu_observe(cpu, CONS32_IR), "ir");
    check(dut.dsp, cons32_cpu_observe(cpu, CONS32_DSP), "dsp");
    check(dut.rsp, cons32_cpu_observe(cpu, CONS32_RSP), "rsp");
    check(dut.tos, cons32_cpu_observe(cpu, CONS32_TOS), "tos");
    check(dut.nos, cons32_cpu_observe(cpu, CONS32_NOS), "nos");
    check(dut.buffered, cons32_cpu_observe(cpu, CONS32_BUFFERED), "buffered");
    check(dut.queued, cons32_cpu_observe(cpu, CONS32_PREFETCHED), "queued");
    check(dut.native_mode, cons32_cpu_observe(cpu, CONS32_NATIVE_MODE), "native_mode");
    check(dut.native_count, cons32_cpu_observe(cpu, CONS32_NATIVE_COUNT), "native_count");
    check(dut.ds_limit, cons32_cpu_observe(cpu, CONS32_DS_LIMIT), "ds_limit");
    check(dut.ds_base, cons32_cpu_observe(cpu, CONS32_DS_BASE), "ds_base");
    check(dut.rs_limit, cons32_cpu_observe(cpu, CONS32_RS_LIMIT), "rs_limit");
    check(dut.rs_base, cons32_cpu_observe(cpu, CONS32_RS_BASE), "rs_base");
    check(dut.ir_address, cons32_cpu_observe(cpu, CONS32_IR_ADDRESS), "ir_address");
    check(dut.ie, cons32_cpu_observe(cpu, CONS32_IE), "ie");
    check(dut.irq, cons32_cpu_observe(cpu, CONS32_IRQ), "irq");
    check(dut.fault_address, cons32_cpu_observe(cpu, CONS32_FAULT_ADDRESS), "fault_address");
    check(dut.fault_vector, cons32_cpu_observe(cpu, CONS32_FAULT_VECTOR), "fault_vector");
    check(dut.fault_count, cons32_cpu_observe(cpu, CONS32_FAULT_COUNT), "fault_count");
    check(dut.fault_first, cons32_cpu_observe(cpu, CONS32_FAULT_FIRST), "fault_first");
    check(dut.fault_kind, cons32_cpu_observe(cpu, CONS32_FAULT_KIND), "fault_kind");
    check(dut.fault_control, cons32_cpu_observe(cpu, CONS32_FAULT_CONTROL), "fault_control");
    check(dut.fault_reply, cons32_cpu_observe(cpu, CONS32_FAULT_REPLY), "fault_reply");
    check(dut.fault_cause, cons32_cpu_observe(cpu, CONS32_FAULT_CAUSE), "fault_cause");
    check(dut.clock_high_latch, cons32_cpu_observe(cpu, CONS32_CLOCK_HIGH_LATCH), "clock_high_latch");
    check(dut.native_length, cons32_cpu_observe(cpu, CONS32_NATIVE_LENGTH), "native_length");
    check(dut.operand, cons32_cpu_observe(cpu, CONS32_NATIVE_OPERAND), "operand");
    check(dut.operand_valid, cons32_cpu_observe(cpu, CONS32_NATIVE_OPERAND_VALID), "operand_valid");
    check(dut.fault_pc, cons32_cpu_observe(cpu, CONS32_FAULT_PC), "fault_pc");
}

inline void check_scratch(Vcons32_lockstep &dut, const void *cpu, EdgeCheck check)
{
    for (int bank = 0; bank <= 1; ++bank) {
        dut.debug_m = bank;
        for (int i = 0; i < (bank ? 16 : 256); ++i) {
            dut.debug_addr = i;
            dut.eval();
            if (bank == 0 && i < 64) {
                uint32_t expected = 0;
                cons32_cpu_stack_buffer(cpu, i, &expected);
                check(dut.debug_stack, expected, "stack slot", i);
            }
            check(dut.debug_data, cons32_cpu_read_scratch(cpu,
                  bank ? CONS32_M : CONS32_A, i), "scratch", i);
        }
    }
}
