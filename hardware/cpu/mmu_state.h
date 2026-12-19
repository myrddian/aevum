/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_MMU_STATE_H
#define CONS32_MMU_STATE_H

#include <stdbool.h>
#include <stdint.h>

/* Each TLB has 16 direct-mapped slots indexed by VA[15:12] (fpga/processor/split/mmu.md). */
#define MMU_TLB_SLOTS UINT32_C(16)

/*
 * One cached user translation, successful or rejected. tag is VA[31:16], frame the physical frame
 * number of the leaf, writable its W bit and status the walk result: 0 or a fault status 2-5.
 * An invalid slot is all zero.
 */
typedef struct {
    uint32_t tag, frame, writable, status;
} TlbEntry;

/*
 * The protected CPU profile of the split native CPU (spec/microarchitecture/protected-profile-v1.md).
 * present and frame_limit are machine configuration: cons32_cpu_configure_mmu sets them and reset
 * and program loads keep them. Everything else is architectural state that reset clears.
 * walk_state is WALK_IDLE or the table level whose read is wanted at walk_address. The read is
 * in flight while the CPU bus holds a BUS_WALK transaction. walk_reads counts the table reads
 * latched since reset for the host and is not architectural.
 */
typedef struct {
    bool present;
    uint32_t frame_limit;
    uint32_t user_mode, enabled, root;
    uint32_t trap_status, trap_va, trap_pc, trap_next;
    uint32_t code_valid, data_valid;
    TlbEntry code[MMU_TLB_SLOTS], data[MMU_TLB_SLOTS];
    uint32_t walk_state, walk_for_data, walk_vpn, walk_address;
    uint64_t walk_reads;
} MmuState;

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
