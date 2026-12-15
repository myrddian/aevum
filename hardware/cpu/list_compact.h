/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_LIST_COMPACT_H
#define CONS32_LIST_COMPACT_H

#include "list_engine.h"

static inline bool compact_list_bank(uint32_t address)
{
    return (address & ~255u) == LIST_CONTROL_BASE + 0x100;
}

bool compact_list_peek(const ListEngine *engine, uint32_t address, uint32_t *value);
uint64_t compact_list_access(ListEngine *engine, uint8_t *devices, uint32_t command,
                             uint32_t address, uint32_t data, uint32_t lanes);
ListRequest compact_list_request(const ListEngine *engine);
void compact_list_complete(ListEngine *engine, const ListRequest *request, uint64_t reply,
                           uint8_t *devices);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
