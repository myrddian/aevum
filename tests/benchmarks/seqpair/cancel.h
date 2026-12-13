/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef SEQ_PAIR_CANCEL_H
#define SEQ_PAIR_CANCEL_H

#include "refresh.h"

enum { UNGUARDED, DEADLINE_ONLY, SPACE_RAM, SPACE_REPEAT };

/* Bench only. Block a replacement prefetch when refresh is due. Sample
 * whether the old read survived before granting the just-freed port.
 * These fixtures have no independent guest DMA. */
static inline bool guard_pending(const Cpu *cpu, uint32_t policy)
{
    return policy != UNGUARDED && cpu->bus_contract_9 && cpu->bus.purpose == BUS_PREFETCH &&
           cpu->refresh_age + 1 >= REFRESH_DEADLINE;
}

/* Alternative for the compact SDRAM scheduler. A first RAM presentation
 * cannot return READY. Leave its slot empty if the CPU flushes that read.
 * Otherwise it stays on the bus and this denial changes nothing.
 * The last policy spends one bit to tolerate an isolated redirect. */
static inline bool space_read(const Cpu *cpu, uint32_t bytes, uint32_t policy, bool *prior)
{
    bool first =
        cpu->bus.purpose == BUS_PREFETCH && cpu->bus.address < bytes && cpu->bus.waited == 0;
    bool deny = first && (policy == SPACE_RAM || (policy == SPACE_REPEAT && *prior));
    *prior = first;
    return deny;
}

/* READY already took the ordinary forced refresh. A retained request
 * still owns the port. Only a discarded wait needs extra settlement. */
static inline bool guard_settle(Cpu *cpu, bool guarded)
{
    if (!guarded || cpu->refresh_age == 0 || cpu->bus.command != CONS32_BUS_IDLE) {
        return false;
    }
    cpu->refresh_age = 0;
    cpu->refresh_edges++;
    return true;
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
