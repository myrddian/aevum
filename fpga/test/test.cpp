// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "lockstep.h"
#include "native_image.h"
extern "C" {
#include "cons32.h"
}
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>


using Words = std::vector<uint64_t>;
using Dispatch = std::vector<uint16_t>;
constexpr uint64_t halt = UINT64_C(6) << 60;

static uint64_t respond_to_bus(Vcons32_lockstep &dut, TestRam &ram, unsigned cmd, uint32_t addr,
                               uint32_t data, uint32_t lanes, bool ready, bool bus_error)
{
    dut.bus_ready = ready;
    bool in_ram = (addr >> 2) < ram.size();
    dut.bus_error = ready && (bus_error || (!in_ram && (addr != ram_size_port || cmd == CONS32_BUS_WRITE)));
    dut.bus_rdata = addr == ram_size_port ? native_ram_size : in_ram ? ram[addr >> 2] : 0;
    if (dut.bus_ready && !dut.bus_error && cmd == CONS32_BUS_WRITE) {
        for (unsigned j = 0; j < 4; ++j) if (lanes & (1u << j)) {
            auto mask = 255u << (8 * j);
            auto &word = ram[addr >> 2];
            word = (word & ~mask) | (data & mask);
        }
    }
    uint64_t response = dut.bus_rdata;
    if (dut.bus_ready) response |= CONS32_BUS_READY;
    if (dut.bus_error) response |= CONS32_BUS_ERROR;
    return response;
}

struct GuestCase {
    TestRam ram;
    unsigned top, depth, instructions;
    unsigned low = 0;
    bool check_low = false;
};

template <typename Check>
static void check_guest_result(const Vcons32_lockstep &dut, const GuestCase *guest, Check check)
{
    if (guest != nullptr) {
        check(dut.tos, guest->top, "expected TOS");
        if (guest->check_low) check(dut.nos, guest->low, "expected low product");
        if (guest->depth != UINT32_MAX) check(dut.buffered, guest->depth, "final stack depth");
        if (guest->instructions) check(dut.native_count, guest->instructions, "guest instructions dispatched");
    }
}

static void run(const char *label, const Words &words, const Dispatch &dispatch,
                unsigned stop_phase, unsigned expected_fault, bool bus_error = false,
                const GuestCase *guest = nullptr, unsigned wait_edges = 2)
{
    Vcons32_lockstep dut;
    std::vector<uint64_t> cpu((cons32_cpu_size() + 7) / 8);
    cons32_cpu_init(cpu.data());
    if (!cons32_cpu_load_program(cpu.data(), words.data(), dispatch.data()))
        throw std::runtime_error("invalid reference image");
    load_stores(dut, words.data(), dispatch.data());
    // Replay after warm reset to check scratch invalidation and both retained stores.
    for (int pass = 0; pass < 2; ++pass) {
        dut.irq = 0;
        dut.reset = 1; edge(dut); dut.reset = 0;
        cons32_cpu_reset(cpu.data());
        TestRam ram = guest ? guest->ram : TestRam{};
        ram.resize(native_ram_size / 4);
        int idle = 0;
        unsigned parked = 0;
        for (int cycle = 0; cycle < 6000; ++cycle) {
            EdgeCheck check{label, uint64_t(cycle), dut.pc};
            check_state(dut, cpu.data(), check);
            check_scratch(dut, cpu.data(), check);
            uint32_t addr, data, lanes, waited;
            auto cmd = cons32_cpu_bus_request(cpu.data(), &addr, &data, &lanes, &waited);
            check(dut.bus_command, cmd, "command"); check(dut.bus_addr, addr, "address");
            check(dut.bus_wdata, data, "write data"); check(dut.bus_lanes, lanes, "lanes");
            if (dut.phase == CONS32_HALTED || dut.phase == CONS32_FAULTED) {
                check(dut.phase, stop_phase, "terminal phase"); check(dut.fault, expected_fault, "terminal fault");
                check_guest_result(dut, guest, check);
                if (++idle == 3) {
                    if (pass == 1) std::cout << label << " clock=" << dut.clocks << " micro-PC=" << dut.pc
                                             << " TOS=" << dut.tos << "\n";
                    break;
                }
            }
            if (cycle == 5999) throw std::runtime_error("timeout");
            check(dut.bus_waited, waited, "bus wait count");
            bool ready = cmd && dut.bus_waited >= wait_edges;
            uint64_t response = respond_to_bus(dut, ram, cmd, addr, data, lanes, ready, bus_error);
            if (dut.phase == CONS32_INTERRUPT_WAIT) ++parked;
            dut.irq = parked == 4;
            cons32_cpu_set_irq(cpu.data(), dut.irq);
            auto event = cons32_cpu_tick_bus(cpu.data(), response);
            edge(dut);
            check(dut.event_code, event, "edge event");
        }
    }
    std::cout << label << " passed\n";
}

// Exercise all three v6 slots, both halves of MULW and underflow before
// the first microinstruction. Compute the oracle with unsigned corrections.
static void check_multiply(const Words &words, const Dispatch &dispatch)
{
    const uint32_t cases[][2] = {
        {0xfffffffe, 0x8000}, {0xffffffff, 1}, {0x80000000, 0x80000000},
        {0x7fffffff, 0x80000001}, {0xfffe8000, 0x28000},
    };
    unsigned wait = 0;
    for (const auto &pair : cases) {
        uint32_t a = pair[0], b = pair[1];
        uint64_t bits = uint64_t(a) * b;
        if (a >> 31) bits -= uint64_t(b) << 32;
        if (b >> 31) bits -= uint64_t(a) << 32;
        for (unsigned op : {0x21, 0x4d, 0x4e, 0x4f}) {
            uint32_t top = bits >> (op == 0x21 ? 0 : op == 0x4e ? 16 : 32);
            bool wide = op == 0x4f;
            GuestCase guest{{(a << 16) | 0x01fe, (a >> 16) | 0x01fe0000, b, op},
                            top, wide ? 2u : 1u, 4, uint32_t(bits), wide};
            run("multiply", words, dispatch, CONS32_HALTED, 0, false, &guest, wait);
        }
        wait++;
    }
    for (unsigned op : {0x4d, 0x4e, 0x4f}) {
        GuestCase guest{{(op << 16) | 0x0701, 0}, 7, 1, 2};
        run("multiply underflow", words, dispatch, CONS32_FAULTED, CONS32_MICRO_TRAP, false, &guest);
    }
}

static void check_clock_context()
{
    Words words(4096, halt);
    Dispatch dispatch(1024, 4096);
    const uint64_t pass_m = UINT64_C(1) << 41;
    const uint64_t from_context = pass_m | (UINT64_C(30) << 26) | (UINT64_C(1) << 24);
    // Seed the high latch, read it, then capture a fresh high half with CLOCK_LO.
    words[0] = pass_m | (UINT64_C(17) << 31) | (UINT64_C(17) << 26) | (2u << 24) | (29u << 16);
    words[1] = from_context | (UINT64_C(16) << 31) | (8u << 16);
    words[2] = from_context | (UINT64_C(15) << 31) | (9u << 16);
    words[3] = from_context | (UINT64_C(16) << 31) | (10u << 16);
    run("clock context read and capture", words, dispatch, CONS32_HALTED, 0);
}

void run_component_suites();

extern "C" int run_rtl_suite(int argc, char **argv)
{
    run_component_suites();
    check_clock_context();
    if (argc != 9) return 2;
    GuestCase guest{load_native_image(argv[4]), 5, 1, 4};
    GuestCase exchange{load_native_image(argv[5]), 61, 63, 490};
    GuestCase underflow{load_native_image(argv[6]), 7, 1, 2};
    GuestCase far{load_native_image(argv[7]), 2, UINT32_MAX, 0};
    GuestCase compiled{load_native_image(argv[8]), 42, 1, 0};
    for (int i = 1; i < 4; ++i) {
        std::ifstream input(argv[i], std::ios::binary);
        char header[8];
        Words words(4096); Dispatch dispatch(1024);
        if (!input.read(header, 8) || std::string(header, 8) != std::string("C32U\3\0\0\0", 8) ||
            !input.read(reinterpret_cast<char *>(words.data()), 32768) ||
            !input.read(reinterpret_cast<char *>(dispatch.data()), 2048))
            throw std::runtime_error("expected little-endian C32U v3");
        run(argv[i], words, dispatch, CONS32_HALTED, 0, false, i == 3 ? &guest : nullptr);
        if (i == 3) run("native add, immediate memory", words, dispatch, CONS32_HALTED, 0, false, &guest, 0);
        if (i == 3) {
            check_multiply(words, dispatch);
            run("RAM-backed stack", words, dispatch, CONS32_HALTED, 0, false, &far, 1);
            run("compiled C recursion", words, dispatch, CONS32_HALTED, 0, false, &compiled, 1);
            run("resident stack exchange", words, dispatch, CONS32_HALTED, 0, false, &exchange, 0);
            run("stack underflow", words, dispatch, CONS32_FAULTED, CONS32_MICRO_TRAP, false, &underflow);
        }
        if (i == 2) run("bus error", words, dispatch, CONS32_FAULTED, CONS32_MEMORY_ERROR, true);
    }
    Words words(4096, halt); Dispatch dispatch(1024, 4096);
    // Populate A0 with all ones and M1 with four, then chain every ALU operation.
    words[0] = (UINT64_C(7)<<41) | (UINT64_C(1)<<24);
    words[1] = (UINT64_C(1)<<41) | (UINT64_C(18)<<26) | (UINT64_C(2)<<24) | (1u<<16);
    for (unsigned op=0; op<16; ++op)
        words[2+op] = (uint64_t(op)<<41) | (UINT64_C(1)<<26) | (1u<<24) |
                      ((op+1)<<16) | (1u<<10) | (op==12 || op==13 ? (4u<<5)|7u : 0u);
    run("all ALU operations", words, dispatch, CONS32_HALTED, 0);
    words[0] = UINT64_C(2)<<60;
    run("recursive call overflow", words, dispatch, CONS32_FAULTED, CONS32_RETURN_OVERFLOW);
    words[0] = UINT64_C(3)<<60;
    run("empty return", words, dispatch, CONS32_FAULTED, CONS32_RETURN_UNDERFLOW);
    words[0] = UINT64_C(5)<<60;
    run("unset dispatch", words, dispatch, CONS32_FAULTED, CONS32_DISPATCH_MISSING);
    words[0] = (UINT64_C(1)<<60) | (UINT64_C(4095)<<45); words[4095] = 0;
    run("PC overflow", words, dispatch, CONS32_FAULTED, CONS32_PC_OVERFLOW);
    Words wait_words(4096, halt);
    Dispatch wait_dispatch(1024, 4096);
    wait_words[0] = (UINT64_C(4)<<60) | (UINT64_C(2)<<24) | (18u<<16);
    wait_dispatch[0] = 8;
    wait_words[8] = (UINT64_C(1)<<41) | (UINT64_C(17)<<26) | (UINT64_C(2)<<24) | (26u<<16);
    wait_words[9] = UINT64_C(0x8000000040000000);
    run("WAITIRQ wake to vector 6", wait_words, wait_dispatch, CONS32_HALTED, 0);
    return 0;
}
