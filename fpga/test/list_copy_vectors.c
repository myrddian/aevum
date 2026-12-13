// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cons32_devices.h"
#include "list_internal.h"
#include "../../kernel/seq_copy.h"

#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

enum { LIST = 0x104, DESC = 0x204, DATA = 0x1000, PEER = 0x4000, WORDS = 192 };
enum scenario { NORMAL, ORDINARY_RAM, SINGLE_WORD, BAD_COUNT, BAD_DIRECTION, SHORT_WINDOW, UNALIGNED,
                BAD_BANK, BAD_INDEX, BAD_OPERAND, UNKNOWN, FALLTHROUGH, READ_FAULT, WRITE_FAULT,
                CANCEL, EMPTY, ZERO_COUNT, SOURCE_OVERRUN, SOURCE_MISALIGNED, SCENARIOS };
static uint8_t ram[32768];
static ListEngine engine;
static const ListDeviceView view = {.ram_bytes = sizeof(ram)};
static uint32_t peer;
static unsigned edges;

static uint32_t physical(uint32_t address)
{
    return address >= CONS32_BLIT_SCRATCH_BASE ? address - CONS32_BLIT_SCRATCH_BASE : address;
}

static void initial_word(uint32_t address, uint32_t word)
{
    assert(physical(address) <= sizeof(ram) - 4);
    cons32_memory_cycle(ram, NULL, sizeof(ram), CONS32_BUS_WRITE, physical(address), word, 15, 1);
    printf("%x %x\n", physical(address), word);
}

static bool descriptor(enum scenario scenario, uint32_t index, uint32_t *words)
{
    SeqConfig config = {.authority = SEQ_AUTH_GRAPHICS, .data_bytes = 4 * (WORDS + 1),
                        .scratch_base = peer, .scratch_bytes = 4 * WORDS};
    words[0] = scenario == SOURCE_MISALIGNED ? 1 : scenario == SOURCE_OVERRUN ? 8 : 4 * index;
    words[1] = peer + (scenario == UNALIGNED ? 1 : scenario == SHORT_WINDOW ? 4 :
                       scenario == BAD_BANK ? 0x01000000 : 0);
    words[2] = scenario == BAD_COUNT ? 262145 : scenario == ZERO_COUNT ? 0 : scenario == SINGLE_WORD ? 1 : WORDS;
    words[3] = scenario == BAD_DIRECTION ? 2 : index;
    return seq_copy_admitted(&config, words, false);
}

/* Compare the kernel rule with the independently implemented C device map on
 * both sides of every 4 KiB boundary, including adjacent banks and scratch. */
static void check_apertures(void)
{
    uint32_t base = CONS32_BLIT_SCRATCH_BASE + 0x1000;
    SeqConfig config = {.authority = SEQ_AUTH_GRAPHICS, .data_bytes = 1048576,
                        .scratch_base = base, .scratch_bytes = 4096};
    ListConfig model = {.authority = LIST_GRAPHICS, .data_bytes = config.data_bytes,
                        .graphics_base = base, .graphics_bytes = config.scratch_bytes};
    for (uint32_t page = 0xf0000000u; page < 0xf02c0000u; page += 4096) {
        for (unsigned direction = 0; direction < 2; direction++) {
            uint32_t desc[4] = {0, page - 4, 2, direction};
            assert(seq_copy_admitted(&config, desc, false) == list_copy_valid(&model, desc, false));
            desc[1] = page;
            assert(seq_copy_admitted(&config, desc, false) == list_copy_valid(&model, desc, false));
        }
    }
    /* V2 accepts a well-formed private descriptor and rejects the retired framebuffer at fetch. */
    uint32_t retired[4] = {0, CONS32_MMIO_BASE, 1, 0};
    assert(seq_copy_admitted(&config, retired, true));
    assert(!list_copy_valid(&model, retired, true));
    retired[0] = config.data_bytes;
    assert(!seq_copy_admitted(&config, retired, true));

    uint32_t stage[4] = {0, LIST_STAGE_BASE + 4 * LIST_STAGE_WORDS - 4, 1, 0};
    assert(seq_copy_admitted(&config, stage, false));
    stage[3] = 1;
    assert(!seq_copy_admitted(&config, stage, false));
    stage[2] = 2;
    stage[3] = 0;
    assert(!seq_copy_admitted(&config, stage, false));
    stage[1] = 0xfffffffcu;
    assert(!seq_copy_admitted(&config, stage, false));
}

static bool admitted(enum scenario scenario)
{
    uint32_t desc[4];
    bool valid = descriptor(scenario, 0, desc) && descriptor(scenario, 1, desc);
    bool rejected = scenario == BAD_COUNT || scenario == BAD_DIRECTION || scenario == SHORT_WINDOW ||
                    scenario == UNALIGNED || scenario == BAD_BANK || scenario == ZERO_COUNT ||
                    scenario == SOURCE_OVERRUN || scenario == SOURCE_MISALIGNED;
    assert(valid == !rejected);
    return valid;
}

static void image(enum scenario scenario)
{
    initial_word(LIST, scenario == EMPTY ? 0 : scenario == UNKNOWN ? 0xf0000000 :
                       scenario == BAD_INDEX ? 0x30000002 : 0x30000000);
    initial_word(LIST + 4, scenario == BAD_OPERAND);
    initial_word(LIST + 8, 0x30000001);
    initial_word(LIST + 12, 0);
    initial_word(LIST + 16, 0);
    initial_word(LIST + 20, 0);
    for (uint32_t i = 0; i < 2; i++) {
        uint32_t words[4];
        assert(descriptor(scenario, i, words));
        words[0] += DATA;
        for (uint32_t j = 0; j < 4; j++) {
            initial_word(DESC + 16 * i + 4 * j, words[j]);
        }
    }
    for (uint32_t i = 0; i <= WORDS; i++) {
        initial_word(DATA + 4 * i, 0xa55a0033u ^ i * 0x100103u);
        initial_word(peer + 4 * i, 0xdeadc0de);
    }
}

static void control(uint32_t command)
{
    uint64_t reply = list_control_access(&engine, NULL, &view, CONS32_BUS_WRITE,
                                         LIST_CONTROL_BASE + 0x124, command, 15, CONS32_BUS_PROFILE_V5_1);
    assert(reply & CONS32_BUS_READY);
    assert(!(reply & (CONS32_BUS_ERROR | CONS32_BUS_REFUSED)));
}

static void launch(enum scenario scenario)
{
    ListChannel *channel = &engine.channels[0];
    channel->config = (ListConfig){
        .list_base = LIST, .list_count = scenario == FALLTHROUGH ? 1 : 3,
        .desc_base = DESC, .desc_count = 2, .data_base = DATA, .data_bytes = 4 * (WORDS + 1),
        .authority = LIST_GRAPHICS, .graphics_base = CONS32_BLIT_SCRATCH_BASE + PEER, .graphics_bytes = 4 * WORDS,
    };
    control(1);
    if (scenario == ORDINARY_RAM) {
        // Exercise the datapath with two physical RAM windows. Public v12 START rejects this profile.
        channel->config.graphics_base = peer;
        assert(!list_config_valid(&channel->config, sizeof(ram), false));
    }
}

static unsigned controls(enum scenario scenario, const ListRequest *r, unsigned edge, bool waited)
{
    ListChannel *ch = &engine.channels[0];
    if (!edge) {
        return 1;
    }
    if (ch->progress == 3 && r->phase == LIST_PHASE_COPY_WRITE && scenario == CANCEL) {
        return 2;
    }
    if (ch->progress == 3 && ((r->phase == LIST_PHASE_COPY_WRITE && scenario == WRITE_FAULT) ||
                             (r->phase == LIST_PHASE_COPY_READ && scenario == READ_FAULT))) {
        return 4;
    }
    if (!waited && edge % 19 == 5) {
        return 16; // Guest clock enable is low. Neither requester nor target advances.
    }
    return waited || edge % 7 != 3 ? 8 : 0;
}

static void trace(enum scenario scenario)
{
    ListChannel *ch = &engine.channels[0];
    bool waited = false;
    for (unsigned edge = 0; edge < 10000; edge++) {
        ListRequest r = {0};
        bool valid = list_request(&engine, 0, &r);
        unsigned ctl = controls(scenario, &r, edge, waited);
        uint64_t reply = 0;
        if (ctl == 1) {
            launch(scenario);
        } else if (ctl == 2) {
            control(2);
        } else if (valid && (ctl == 4 || ctl == 8)) {
            reply = ctl == 4 ? CONS32_BUS_READY | CONS32_BUS_ERROR :
                    cons32_memory_cycle(ram, NULL, sizeof(ram), r.command, physical(r.address), r.data, 15, waited);
            list_complete(&engine, &r, reply);
        }
        waited = valid && ctl == 8 && !(reply & CONS32_BUS_READY);
        if (ctl != 16) {
            list_step(&engine);
        }
        printf("%x %x %x %x %" PRIx64 " %x %x %x %x %x\n", ctl, valid ? r.command : 0,
               r.address, r.data, reply, ch->state, ch->error, ch->error_address, ch->pc, ch->progress);
        edges++;
        if (ch->state >= LIST_DONE) {
            uint32_t expected = scenario <= SINGLE_WORD || scenario == EMPTY ? LIST_DONE :
                                scenario == CANCEL ? LIST_CANCELLED : LIST_ERROR;
            assert(ch->state == expected);
            return;
        }
    }
    assert(0 && "list did not terminate");
}

int main(void)
{
    check_apertures();
    unsigned accepted = 0;
    peer = CONS32_BLIT_SCRATCH_BASE + PEER;
    for (enum scenario scenario = NORMAL; scenario < SCENARIOS; scenario++) {
        accepted += admitted(scenario);
    }
    printf("%x\n", accepted);
    for (enum scenario scenario = NORMAL; scenario < SCENARIOS; scenario++) {
        memset(&engine, 0, sizeof(engine));
        peer = (scenario == ORDINARY_RAM ? 0 : CONS32_BLIT_SCRATCH_BASE) + PEER;
        if (!admitted(scenario)) {
            continue;
        }
        printf("%x %x\n", scenario == FALLTHROUGH ? 1 : 3, 14 + 2 * (WORDS + 1));
        image(scenario);
        trace(scenario);
        for (uint32_t i = 0; i <= WORDS; i++) {
            uint32_t data = (uint32_t)cons32_memory_cycle(ram, NULL, sizeof(ram), CONS32_BUS_READ,
                                                         DATA + 4 * i, 0, 15, 1);
            uint32_t other = (uint32_t)cons32_memory_cycle(ram, NULL, sizeof(ram), CONS32_BUS_READ,
                                                          PEER + 4 * i, 0, 15, 1);
            printf("%x %x\n", data, other);
        }
    }
    fprintf(stderr, "%u C requester edges in %u admitted cases, %u descriptors rejected in software\n",
            edges, accepted, SCENARIOS - accepted);
    return ferror(stdout);
}
