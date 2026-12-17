// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

// Standalone reference policy for a CPU-side translation stage.
// The mock CSC accepts on the first eligible edge and may delay its reply.
#include "protection.h"
#include <assert.h>
#include <stddef.h>

static enum reason translate(struct gate *g)
{
    struct access_request r = g->request;
    if (!r.user) {
        if (r.kind == EXECUTE && r.address >= 0x01000000 && r.address < 0xfffe0000)
            return PERMISSION;
        g->physical = r.address;
        return OK;
    }
    // Full 32-bit VA, split into directory, leaf and byte offset (10/10/12).
    const struct page_leaf *leaf = g->directory[r.address >> 22];
    if (!leaf || r.address < 4096) return MISSING;
    uint32_t entry = leaf->entry[(r.address >> 12) & 0x3ff];
    if (!(entry & VALID)) return MISSING;
    if (!(entry & USER_PAGE)) return PERMISSION;
    if ((entry & WRITABLE) && (entry & EXECUTABLE)) return PERMISSION;
    if (r.kind == EXECUTE && !(entry & EXECUTABLE)) return PERMISSION;
    if (r.kind == WRITE_WORD && !(entry & WRITABLE)) return PERMISSION;
    // Reject absent frames before issue. Never mask the frame to the RAM size.
    if ((entry >> 12) >= g->ram_frames) return FRAME_RANGE;
    g->physical = (entry & 0xfffff000u) | (r.address & 4095u);
    return OK;
}

bool gate_start(struct gate *g, struct access_request r)
{
    if (g->stage != FREE) return false;
    g->stage = LOOKUP;
    g->request = r;
    g->fault = OK;
    g->discarded = false;
    return true;
}

static void reject(struct gate *g)
{
    g->stage = g->request.kind == EXECUTE ? POISONED : TRAPPED;
}

void gate_tick(struct gate *g, bool drained, bool older_fault)
{
    if (g->stage != LOOKUP) return;
    if (older_fault) {
        g->stage = FREE;
        return;
    }
    if (!drained && g->request.kind != EXECUTE) return;
    g->fault = translate(g);
    if (g->fault != OK) {
        reject(g);
        return;
    }
    g->transactions++;
    g->stage = ISSUED;
}

void gate_reply(struct gate *g, bool bus_error)
{
    assert(g->stage == ISSUED);
    g->stage = FREE;
    if (!g->discarded && bus_error) {
        g->fault = BUS;
        reject(g);
    }
}

void gate_redirect(struct gate *g)
{
    if (g->request.kind != EXECUTE) return;
    if (g->stage == ISSUED) g->discarded = true;
    if (g->stage == LOOKUP || g->stage == POISONED) {
        g->fault = OK;
        g->stage = FREE;
    }
}

void gate_consume(struct gate *g)
{
    assert(g->stage == POISONED);
    g->stage = TRAPPED;
}

bool gate_switch(struct gate *g, bool drained)
{
    if (!drained || g->stage != FREE) return false;
    for (unsigned i = 0; i < 1024; i++) g->directory[i] = NULL;
    return true;
}
