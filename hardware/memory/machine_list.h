/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_MACHINE_LIST_H
#define AEVUM_MACHINE_LIST_H

#include "../devices/graphics_layout.h"
#include "aevum_devices.h"
#include "cpu_state.h"

typedef struct {
    BusState bus;
    uint32_t source;
} MachinePort;

static inline bool machine_device_address(uint32_t address)
{
    return (AEVUM_MMIO_BASE <= address && address < AEVUM_MMIO_END) ||
           (AEVUM_GFX_BASE <= address && address < AEVUM_GFX_END);
}

static inline bool machine_device_selected(uint32_t address, const uint8_t *devices)
{
    return machine_device_address(address) || ((address >> 24) == 0xf0 && graphics_is_compact(devices));
}

/* Inspection of the one physical port, never the parked CPU record. */
MachinePort machine_port(const Cpu *cpu);
uint64_t machine_compact_cycle(uint8_t *devices, BusState bus, bool list);

ListDeviceView machine_list_device_view(const Cpu *cpu, const uint8_t *devices, uint32_t ram_bytes);
bool machine_list_needs_tick(const Cpu *cpu, const uint8_t *devices);
uint32_t machine_list_quiet_edges(const Cpu *cpu, const uint8_t *devices);
void machine_list_idle_cooldown(Cpu *cpu);

/* The caller samples IRQ before invoking this, on an advancing machine edge. */
uint32_t machine_list_edge(Cpu *cpu, uint8_t *ram, const uint8_t *rom, uint32_t ram_bytes,
                           uint8_t *devices, uint64_t *reply, void *profile);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
