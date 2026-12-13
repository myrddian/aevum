// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the production C arbiter. Its CPU and list request producers are driven independently.
#include "list_bus.h"
#include "bus_unit.h"

#include <assert.h>
#include <stdio.h>

static Cpu cpu;
static uint32_t tick, masks[4], next_normal, demand, deny, seed = 0x281023u;
static bool after_step, terminal, cancel_cpu;
static uint32_t grants[4], borrowed, retries, cancelled_retries, idle_completions;

uint32_t oracle_edge(Cpu *, uint64_t, uint32_t, bool, uint32_t *, uint8_t *, const ListPcmView *);

static uint32_t random_word(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

bool fixture_request(const ListEngine *engine, uint32_t index, ListRequest *request)
{
    (void)engine;
    for (int priority = LIST_TIMED; priority >= LIST_NORMAL; priority--) {
        uint32_t mask = after_step && priority == LIST_NORMAL ? next_normal : masks[priority];
        if ((mask & (1u << index)) == 0) {
            continue;
        }
        uint32_t address = UINT32_C(0xf0000000) + 16 * tick + 4 * index;
        bool write = (tick + index) & 1;
        *request = (ListRequest){
            .channel = index, .priority = (uint32_t)priority, .generation = 1, .phase = LIST_PHASE_PAIR0,
            .command = write ? CONS32_BUS_WRITE : CONS32_BUS_READ, .address = address,
            .data = write ? ~address : 0, .lanes = 15,
        };
        return true;
    }
    return false;
}

// All candidate classes, including the PCM watermarks, are presented by fixture_request.
bool fixture_pcm(const ListEngine *engine, const ListPcmView *pcm, const uint8_t *devices,
                 uint32_t index, ListRequest *request)
{
    (void)engine;
    (void)pcm;
    (void)devices;
    (void)index;
    (void)request;
    return false;
}

uint32_t fixture_step(ListEngine *engine)
{
    (void)engine;
    after_step = true;
    return 0;
}

uint32_t fixture_cpu(Cpu *state, uint64_t reply)
{
    BusState *bus = &state->bus;
    deny = state->list_bus.deny;
    if ((reply & CONS32_BUS_READY) || cancel_cpu) {
        *bus = (BusState){0};
    } else if (bus->command && bus->waited != UINT32_MAX) {
        bus->waited++;
    }
    if (!bus->command && demand && !(deny & demand) && !terminal) {
        *bus = (BusState){.command = demand == BUS_DENY_OWN ? CONS32_BUS_WRITE : CONS32_BUS_READ,
                          .address = 4 * tick, .data = demand == BUS_DENY_OWN ? tick : 0,
                          .lanes = demand == BUS_DENY_OWN ? 3 : 15};
    }
    if (terminal) {
        *bus = (BusState){0};
    }
    state->exec.phase = terminal ? CONS32_HALTED : CONS32_EXECUTE;
    state->exec.clocks++;
    return CONS32_ADVANCED;
}

static void print_bus(BusState bus)
{
    printf(" %x %x %x %x %x", bus.command, bus.address, bus.data, bus.lanes, bus.waited);
}

static void edge(bool advance, bool ready, bool lock, bool discard)
{
    ListRequest old = cpu.list_bus.request;
    BusState before = cpu.bus;
    bool presented = old.command || before.command;
    bool hold = old.command && !ready;
    uint64_t reply = ready ? CONS32_BUS_READY : lock ? CONS32_BUS_LOCK_WAIT : 0;
    uint32_t armed = 0;
    after_step = false;
    deny = 0;
    cpu.list.timed_edge = cpu.exec.clocks + 1;
    if (advance) {
        oracle_edge(&cpu, reply, 0, presented, &armed, NULL, NULL);
    }
    ListRequest next = cpu.list_bus.request;
    bool grant = advance && !hold && next.command;
    if (grant) {
        grants[next.priority]++;
        borrowed += lock && before.command && cpu.bus.command;
    }
    retries += old.command && before.command && cpu.bus.command && ready && !next.command;
    cancelled_retries += old.command && before.command && cancel_cpu && !cpu.bus.command;
    idle_completions += old.command && ready && !grant;
    printf("%x %x %x %x %x %x %x %x %x %x", tick, advance, terminal, ready, lock, discard,
           masks[LIST_TIMED], masks[LIST_CRITICAL], masks[LIST_URGENT], next_normal);
    print_bus(before);
    print_bus(cpu.bus);
    printf(" %x %x %x %x", deny, grant, next.channel, advance && old.command && ready);
    if (advance && discard) {
        cpu.list_bus.request = (ListRequest){0};
        cpu.list_bus.waited = 0;
    }
    ListRequest active = cpu.list_bus.request;
    BusState physical = cpu.bus;
    if (active.command) {
        physical = (BusState){.command = active.command, .address = active.address, .data = active.data,
                              .lanes = active.lanes, .waited = cpu.list_bus.waited};
    }
    printf(" %x %x", active.command != 0, active.channel);
    print_bus(physical);
    puts("");
    tick++;
}

static void random_edge(void)
{
    uint32_t bits = random_word();
    // Each channel has at most one priority candidate. Local decode may create a normal candidate.
    masks[LIST_TIMED] = (bits & 31) == 0 ? 1u << ((bits >> 5) & 3) : 0;
    masks[LIST_CRITICAL] = ((bits >> 7) & 3) == 0 ? 1u << ((bits >> 9) & 3) : 0;
    masks[LIST_URGENT] = (bits >> 11) & 15;
    uint32_t preferred = masks[LIST_TIMED] | masks[LIST_CRITICAL] | masks[LIST_URGENT];
    next_normal = ((bits >> 15) & 15) & ~preferred;
    demand = ((bits >> 19) & 3) % 3;
    bool ready = ((bits >> 21) & 3) != 0 && (cpu.bus.command || cpu.list_bus.request.command);
    bool lock = !ready && !cpu.list_bus.request.command && cpu.bus.command && (bits & (1u << 23));
    cancel_cpu = cpu.bus.command == CONS32_BUS_READ && ((bits >> 24) & 3) == 0;
    terminal = ((bits >> 26) & 31) == 0;
    edge((bits >> 28) != 0, ready, lock, (bits >> 24) == 0);
}

int main(void)
{
    next_normal = 15;
    for (unsigned i = 0; i < 256; i++) {
        edge(true, cpu.list_bus.request.command != 0, false, false);
        if ((i & 1) == 0) {
            assert(cpu.list_bus.request.channel == (i / 16) % 4);
        }
    }
    for (unsigned i = 0; i < 32768; i++) {
        random_edge();
    }
    for (unsigned i = 0; i < 4; i++) {
        assert(grants[i] > 100);
    }
    assert(borrowed && retries && cancelled_retries && idle_completions);
    fprintf(stderr, "C arbitration grants normal=%u urgent=%u critical=%u timed=%u, borrowed=%u, retries=%u\n",
            grants[0], grants[1], grants[2], grants[3], borrowed, retries);
    return 0;
}
