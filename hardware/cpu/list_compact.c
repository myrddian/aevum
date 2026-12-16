/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "list_compact.h"

#include "../devices/internal.h"
#include "list_internal.h"

/* Only these CPU-local registers exist on cons32_dual_cpu_port. Other E-page
 * addresses, including SYSTEM_FEATURES and the retired staging RAM, are shared. */
static bool compact_register(uint32_t address)
{
    uint32_t offset = address & 127;
    return compact_list_bank(address) && !(offset & 3) &&
           (offset <= 12 || offset == 0x24 || offset == 0x28 ||
            (offset >= 0x30 && offset <= 0x40));
}

bool compact_list_peek(const ListEngine *engine, uint32_t address, uint32_t *value)
{
    /* The readable subset shares the full engine's register offsets and encoding. */
    return compact_register(address) &&
           list_control_peek(engine, &(ListDeviceView){0}, address, value);
}

static uint64_t compact_put(ListEngine *engine, uint8_t *devices, uint32_t address, uint32_t data)
{
    uint32_t index = (address >> 7) & 1;
    ListChannel *job = &engine->channels[index];
    uint32_t offset = address & 127;
    bool busy = list_channel_active(job);
    if (busy && (offset <= 12 || (offset == 0x24 && data == 1))) {
        return BUS_REFUSAL(BUSY);
    }
    switch (offset) {
    case 0x00: job->config.list_base = data & ~3u; break;
    case 0x04: job->config.list_count = data & 0x1fff; break;
    case 0x08: job->config.desc_base = data & ~3u; break;
    case 0x0c: job->config.desc_count = data & 0x1ff; break;
    case 0x24:
        if (data == 2) {
            if (busy) {
                list_terminal(engine, index, LIST_CANCELLED, 0, 0);
                cons32_devices_seq_irq(devices);
            }
        } else if (data == 1 && job->config.list_count != 0) {
            *job = (ListChannel){.config = job->config, .state = LIST_ACCEPTED,
                                 .phase = LIST_PHASE_PAIR0};
        } else {
            return BUS_REFUSAL(VALUE);
        }
        break;
    case 0x34: job->events &= ~data; break;
    default: return BUS_REFUSAL(DIRECTION);
    }
    return CONS32_BUS_READY;
}

uint64_t compact_list_access(ListEngine *engine, uint8_t *devices, uint32_t command,
                             uint32_t address, uint32_t data, uint32_t lanes)
{
    if (command == CONS32_BUS_IDLE) {
        return 0;
    }
    if (!compact_register(address) || lanes == 0 || lanes > 15 ||
        (command != CONS32_BUS_READ && command != CONS32_BUS_WRITE)) {
        return BUS_FAILURE;
    }
    bool write = command == CONS32_BUS_WRITE;
    uint64_t reply;
    uint32_t value;
    if (lanes != 15) {
        reply = BUS_REFUSAL(WIDTH);
    } else if (write) {
        reply = compact_put(engine, devices, address, data);
    } else {
        reply = compact_list_peek(engine, address, &value) ?
                CONS32_BUS_READY | value : BUS_REFUSAL(DIRECTION);
    }
    return device_bus_reply(reply, CONS32_BUS_PROFILE_V5_1, write, lanes);
}

/* The selected request is frozen by the arbiter until READY. COPY indexes
 * words in both directions. Reverse swaps the bases and never decrements. */
ListRequest compact_list_request(const ListEngine *engine)
{
    uint32_t index = engine->normal_channel;
    if (!list_channel_active(&engine->channels[index])) {
        index ^= 1;
    }
    const ListChannel *job = &engine->channels[index];
    ListRequest request = {.channel = index, .phase = job->phase, .lanes = 15,
                           .command = CONS32_BUS_READ};
    switch (job->phase) {
    case LIST_PHASE_PAIR0:
    case LIST_PHASE_PAIR1:
        request.address = job->config.list_base + 8 * job->pc + 4 * (job->phase == LIST_PHASE_PAIR1);
        break;
    case LIST_PHASE_DECODE:
        request.command = CONS32_BUS_WRITE;
        request.address = list_move_address(job->pair[0]);
        request.data = job->pair[1];
        break;
    case LIST_PHASE_DESCRIPTOR:
        request.address = job->config.desc_base + 16 * (job->pair[0] & 255) + 4 * job->desc_read;
        break;
    case LIST_PHASE_COPY_READ:
    case LIST_PHASE_COPY_WRITE: {
        bool write = job->phase == LIST_PHASE_COPY_WRITE;
        bool fixed = (job->pair[1] & (write ? 0x200u : 0x100u)) != 0;
        request.address = job->desc[write ^ (job->desc[3] & 1)] & ~3u;
        if (!fixed) {
            request.address += 4 * job->progress;
        }
        if (write) {
            request.command = CONS32_BUS_WRITE;
            request.data = job->copy_word;
        }
        break;
    }
    default: return (ListRequest){0};
    }
    return request;
}

static void compact_retire(ListEngine *engine, uint32_t index, uint32_t target, uint8_t *devices)
{
    ListChannel *job = &engine->channels[index];
    job->pc = target & 0x1fff;
    if (job->pc >= job->config.list_count) {
        list_terminal(engine, index, LIST_ERROR, LIST_INVALID, 0);
        cons32_devices_seq_irq(devices);
    } else {
        list_next(job, job->pc);
    }
}

/* Decode on the operand completion edge. There is one 16-bit loop counter,
 * no preflight, and a pulse on each event even when its sticky bit was set. */
static void compact_operand(ListEngine *engine, uint32_t index, uint32_t operand, uint8_t *devices)
{
    ListChannel *job = &engine->channels[index];
    uint32_t argument = list_argument(job->pair[0]);
    uint32_t target = job->pc + 1;
    job->pair[1] = operand;
    job->flags |= LIST_WORD1;
    switch (list_opcode(job->pair[0])) {
    case LIST_END:
        list_terminal(engine, index, LIST_DONE, 0, 0);
        cons32_devices_seq_irq(devices);
        return;
    case LIST_MOVE:
        job->phase = LIST_PHASE_DECODE;
        return;
    case LIST_COPY:
        if (argument >= job->config.desc_count || (operand & ~0x300u)) {
            list_terminal(engine, index, LIST_ERROR, LIST_INVALID, 0);
            cons32_devices_seq_irq(devices);
            return;
        }
        job->progress = 0;
        job->phase = LIST_PHASE_DESCRIPTOR;
        return;
    case LIST_SIGNAL:
        job->events |= 1u << (argument & 15);
        cons32_devices_seq_irq(devices);
        break;
    case LIST_LOOP: {
        uint32_t passes = job->loop_remaining ? job->loop_remaining : (argument & 0xffff);
        job->loop_remaining = (passes - 1) & 0xffff;
        if (passes != 1) {
            target = operand;
        }
        break;
    }
    case LIST_JUMP:
        target = operand;
        break;
    default:
        list_terminal(engine, index, LIST_ERROR, LIST_INVALID, 0);
        cons32_devices_seq_irq(devices);
        return;
    }
    compact_retire(engine, index, target, devices);
}

void compact_list_complete(ListEngine *engine, const ListRequest *request, uint64_t reply,
                           uint8_t *devices)
{
    uint32_t index = request->channel;
    ListChannel *job = &engine->channels[index];
    engine->normal_channel = index ^ 1;
    if (reply & (CONS32_BUS_ERROR | CONS32_BUS_REFUSED)) {
        list_terminal(engine, index, LIST_ERROR, LIST_ENDPOINT, request->address);
        cons32_devices_seq_irq(devices);
        return;
    }
    switch (request->phase) {
    case LIST_PHASE_PAIR0:
        job->pair[0] = (uint32_t)reply;
        job->flags = LIST_WORD0;
        job->state = LIST_RUNNING;
        job->phase = LIST_PHASE_PAIR1;
        break;
    case LIST_PHASE_PAIR1:
        compact_operand(engine, index, (uint32_t)reply, devices);
        break;
    case LIST_PHASE_DESCRIPTOR:
        job->desc[job->desc_read++] = (uint32_t)reply;
        if (job->desc_read == 4) {
            job->phase = LIST_PHASE_COPY_READ;
        }
        break;
    case LIST_PHASE_COPY_READ:
        job->copy_word = (uint32_t)reply;
        job->phase = LIST_PHASE_COPY_WRITE;
        break;
    case LIST_PHASE_COPY_WRITE:
        job->progress = (job->progress + 1) & 0x7ffff;
        if (job->progress != (job->desc[2] & 0x7ffff)) {
            job->phase = LIST_PHASE_COPY_READ;
            break;
        }
        compact_retire(engine, index, job->pc + 1, devices);
        break;
    case LIST_PHASE_DECODE:
        compact_retire(engine, index, job->pc + 1, devices);
        break;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
