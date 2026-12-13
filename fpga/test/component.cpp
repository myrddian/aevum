// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "lockstep.h"
#include <memory>

extern "C" {
int reference_word_valid(uint64_t word);
void test_sequencer();
void test_bus();
void test_stack();
void test_coherence();
void test_stack_ports();
void test_return_stack();
void test_packed_boundaries();
void test_packed_native();
void test_mret();
void test_irq();
void test_fault();
void test_cpu_refusal();
}

// Each component bench loads a fresh image through the same public programming pins.
static std::unique_ptr<Vcons32_lockstep> core;
static const void *active_cpu;
static const char *suite;
static unsigned images, edges;

extern "C" uint32_t rtl_load(void *cpu, const uint64_t *control, const uint16_t *dispatch, uint32_t profile)
{
    uint32_t ok = cons32_cpu_load_program_profile(cpu, control, dispatch, profile);
    if (ok) {
        core = std::make_unique<Vcons32_lockstep>();
        load_stores(*core, control, dispatch);
        active_cpu = cpu;
        ++images;
    }
    return ok;
}

extern "C" uint32_t rtl_tick(void *cpu, uint64_t response)
{
    if (cpu != active_cpu || !core) std::abort();
    core->irq = cons32_cpu_observe(cpu, CONS32_IRQ);
    core->bus_ready = (response & CONS32_BUS_READY) != 0;
    core->bus_error = (response & CONS32_BUS_ERROR) != 0;
    core->bus_refused = (response & CONS32_BUS_REFUSED) != 0;
    core->refusal_reason = response >> CONS32_BUS_REFUSAL_SHIFT;
    core->bus_rdata = uint32_t(response);
    core->eval();
    EdgeCheck check{suite, cons32_cpu_observe(cpu, CONS32_CLOCKS), core->pc};
    uint32_t addr, data, lanes, waited;
    uint32_t command = cons32_cpu_bus_request(cpu, &addr, &data, &lanes, &waited);
    check(core->bus_command, command, "command");
    check(core->bus_addr, addr, "address");
    check(core->bus_wdata, data, "write data");
    check(core->bus_lanes, lanes, "lanes");
    check(core->bus_waited, waited, "wait count");
    uint32_t event = cons32_cpu_tick_bus(cpu, response);
    edge(*core);
    check.cycle = cons32_cpu_observe(cpu, CONS32_CLOCKS);
    check(core->event_code, event, "edge event");
    check_state(*core, cpu, check);
    check_scratch(*core, cpu, check);
    ++edges;
    return event;
}

extern "C" uint32_t rtl_load_default(void *cpu, const uint64_t *control, const uint16_t *dispatch)
{
    return rtl_load(cpu, control, dispatch, CONS32_BUS_PROFILE_V5_1);
}

extern "C" uint32_t rtl_tick_default(void *cpu)
{
    return rtl_tick(cpu, CONS32_BUS_READY | CONS32_BUS_ERROR);
}

extern "C" void rtl_reset(void *cpu)
{
    cons32_cpu_reset(cpu);
    core->reset = 1;
    core->irq = 0;
    edge(*core);
    core->reset = 0;
}

extern "C" void rtl_snoop(void *cpu, uint32_t address, uint32_t length)
{
    cons32_cpu_snoop_ram_write(cpu, address, length);
    core->host_command = Snoop;
    core->host_addr = address;
    core->host_data = length;
    edge(*core);
    core->host_command = Run;
}

static uint32_t program_word(uint32_t result, uint32_t address, uint64_t value, bool control)
{
    if (program_entry(*core, address, value, control) != result) std::abort();
    return result;
}

extern "C" uint32_t rtl_write_control(void *cpu, uint32_t address, uint64_t value)
{
    return program_word(cons32_cpu_write_control(cpu, address, value), address, value, true);
}

extern "C" uint32_t rtl_write_dispatch(void *cpu, uint32_t address, uint32_t value)
{
    return program_word(cons32_cpu_write_dispatch(cpu, address, value), address, value, false);
}
// Probe both arbitrary encodings and single-field mutations of accepted words.
static void check_programming()
{
    Vcons32_lockstep dut;
    dut.reset = 1;
    uint64_t random = UINT64_C(0xd6e8feb86659fd93);
    uint64_t valid = 0;
    for (unsigned i = 0; i < 65536; ++i) {
        random ^= random << 13;
        random ^= random >> 7;
        random ^= random << 17;
        uint64_t candidate = i % 3 ? valid ^ (UINT64_C(1) << (random & 63)) : random;
        bool accepted = program_entry(dut, 0, candidate, true);
        bool expected = reference_word_valid(candidate);
        EdgeCheck{"control-store validation", i, 0}(accepted, expected, "accepted");
        if (expected) valid = candidate;
    }
}

void run_component_suites()
{
    check_programming();
    struct Suite { const char *name; void (*run)(); };
    const Suite suites[] = {
        {"sequencer", test_sequencer},
        {"memory bus", test_bus}, {"stack", test_stack}, {"coherence", test_coherence},
        {"stack RAM ports", test_stack_ports},
        {"return stack", test_return_stack}, {"packed boundaries", test_packed_boundaries},
        {"packed native", test_packed_native},
        {"micro-return clear", test_mret}, {"interrupt", test_irq}, {"faults", test_fault},
        {"refusals", test_cpu_refusal}
    };
    for (const Suite &test : suites) {
        suite = test.name;
        images = 0;
        edges = 0;
        test.run();
        std::printf("%s: %u images, %u matched edges\n", suite, images, edges);
    }
    core.reset();
}
