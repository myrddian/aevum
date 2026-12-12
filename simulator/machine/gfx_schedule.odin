/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package machine

// Experimental in-order issue. CP snapshots state for a draw, spends DRAW_BASE
// edges dispatching and can then process state while workers render. All transfers,
// fences, band boundaries and END drain the workers. Workers have independent ports.
// No prediction here feeds back into FRAME_COST, the timeline or the device.
Gfx_Issue :: struct {
	worker, start, finish, hazard, capacity, drain: u32,
}

Gfx_Waits :: struct {
	hazard, capacity, drain: u32,
}

Gfx_Schedule :: struct {
	edges, hazard, capacity, drain, parallel, second: u32,
}

@(private = "file")
Worker :: struct {
	first, end, ready: u32,
}

@(private)
is_draw :: proc(r: Gfx_Work) -> bool {
	return r.opcode == 0x20 || r.opcode == 0x21
}

// All pending drawings read immutable inputs and write the same band. Use
// conservative half-open output byte intervals, including intervening row gaps.
// Attribute a wait for a conflicting writer first, then any residual capacity wait.
@(private = "file")
issue :: proc(r: Gfx_Work, ports: []Worker, time: ^u32, total: ^Gfx_Schedule) -> (s: Gfx_Issue) {
	ready := time^
	selected := 0
	latest: u32
	for w, i in ports {
		latest = max(latest, w.ready)
		if w.ready < ports[selected].ready {
			selected = i
		}
		if r.groups != 0 && r.first < w.end && w.first < r.end {
			ready = max(ready, w.ready)
		}
	}
	if is_draw(r) && r.groups != 0 {
		s.hazard = ready - time^
		s.capacity = max(ready, ports[selected].ready) - ready
		time^ = ready + s.capacity + 4
		s.worker = u32(selected + 1)
		s.start = time^
		s.finish = s.start + r.edges - 4
		if latest > s.start {
			total.parallel += min(latest, s.finish) - s.start
		}
		if selected == 1 {
			total.second += 1
		}
		ports[selected] = {r.first, r.end, s.finish}
	} else {
		if r.opcode == 0 || r.opcode >= 0x22 {
			s.drain = max(time^, latest) - time^
		}
		time^ += s.drain
		s.start = time^
		time^ += r.edges
		s.finish = time^
	}
	total.hazard += s.hazard
	total.capacity += s.capacity
	total.drain += s.drain
	return
}

@(private)
replay_draws :: proc(p: ^Gfx_Profile, workers: int) -> (total: Gfx_Schedule) {
	ports: [2]Worker
	time: u32
	for &event in p.events {
		s := issue(event.work, ports[:workers], &time, &total)
		if event.work.band != 0 {
			band := &p.bands[event.work.band - 1]
			waits := &band.one if workers == 1 else &band.two
			waits.hazard += s.hazard
			waits.capacity += s.capacity
			waits.drain += s.drain
		}
		if workers == 1 {
			event.one = s
		} else {
			event.two = s
		}
	}
	total.edges = time + p.cost - p.total.edges
	return
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
