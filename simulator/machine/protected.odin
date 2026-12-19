/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package machine

import cpu "cons32:simulator/bindings"

// The protected profile of the split native CPU (spec/microarchitecture/protected-profile-v1.md):
// privilege, the code and data TLBs, the page walker and the user trap record. It runs the
// stack-v6-mmu handlers, which a host passes to load_native.

// The user trap record and the host-only count of page-table reads since reset.
Protection :: struct {
	user:                      bool,
	root, ctrl:                u32,
	status, va, pc, next:      u32,
	walk_reads:                u64,
}

// Whether the CPU has the protected profile.
protected :: proc(machine: ^Machine) -> bool {
	return cpu.cons32_cpu_observe(machine.cpu_state, .MMU_Frames) != 0
}

// Selects the protected profile for the machine's RAM. Call before loading the MMU handlers. Reset
// and program loads keep it. False only for a machine that cannot have it.
configure_mmu :: proc(machine: ^Machine) -> bool {
	return cpu.cons32_cpu_configure_mmu(machine.cpu_state, machine.ram_bytes) != 0
}

protection :: proc(machine: ^Machine) -> Protection {
	state := machine.cpu_state
	return {
		user = cpu.cons32_cpu_observe(state, .User_Mode) != 0,
		root = observe(state, .MMU_Root),
		ctrl = observe(state, .MMU_Ctrl),
		status = observe(state, .MMU_Status),
		va = observe(state, .MMU_VA),
		pc = observe(state, .MMU_PC),
		next = observe(state, .MMU_Next),
		walk_reads = cpu.cons32_cpu_observe(state, .MMU_Walk_Reads),
	}
}

// Advances one machine edge, as the monitor's per-edge loops do. Idle once the CPU has stopped.
step_edge :: proc(machine: ^Machine) -> cpu.Event {
	return clock_edge(machine, nil)
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
