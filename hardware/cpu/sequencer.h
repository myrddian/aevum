/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_SEQUENCER_H
#define AEVUM_SEQUENCER_H

#include "cpu_state.h"

/* The only edge entry point. Returns a aevum_event. */
uint32_t aevum_sequencer_edge(Cpu *cpu, uint64_t response);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
