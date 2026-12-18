/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness
 * for a particular purpose. See LICENSE for the terms governing use and redistribution.
 */

// Scheduling experiment only. No pixel arithmetic, cache simulation or time prediction.
// Run with node proposed-pp-schedule.js. A letter describes the FETCH half of each PC.
const programs = {
    chrome: "AAA-RL---",
    velvet: "A-",
    control: "A---------------"
}

function group(id, admission, program) {
    return {
        id, admission, program, pc: 0, next: 0, ready: admission + 1,
        samples: new Map(), output: Infinity
    }
}

function canFetch(g, tick) {
    if (g.admission >= tick || g.next === g.program.length || g.samples.size === 2) return false
    // R needs the coordinates written by the two preceding ADDs, through PC 3.
    return g.program[g.next] !== "R" || (g.pc === g.next && tick >= g.ready)
}

function canIssue(g, tick) {
    if (tick < g.ready || g.pc === g.program.length) return false
    return g.program[g.pc] === "-" || g.samples.get(g.pc) <= tick
}

function schedule(program, capacity, count, lead = 10) {
    const live = [], slots = Array(capacity).fill(0)
    const trace = {admit: [], fetch: [], issue: [], retire: [], write: []}
    let admitted = 0, output = 0, tick = 0
    while (output < count) {
        if (tick > count * 512) throw Error("No progress")
        if (admitted < count && slots[admitted % capacity] <= tick) {
            trace.admit[tick] = admitted
            slots[admitted % capacity] = Infinity
            live.push(group(admitted++, tick, program))
        }
        // Oldest eligible group in each selector. Both use the pre-edge state.
        const t = live.find(g => canFetch(g, tick))
        const i = live.find(g => canIssue(g, tick))
        if (t) {
            trace.fetch[tick] = [t.id, t.next]
            t.samples.set(t.next, tick + lead)
            do { t.next++ } while (t.program[t.next] === "-")
        }
        if (i) {
            trace.issue[tick] = [i.id, i.pc]
            trace.retire[tick + 3] = [i.id, i.pc]
            i.samples.delete(i.pc)
            i.pc++
            i.ready = tick + 4
            if (i.pc === program.length) i.output = i.ready
        }
        if (live[0].output <= tick) {
            const g = live.shift()
            if (g.id !== output || g.samples.size) throw Error("Invalid output order")
            trace.write[tick] = g.id
            // Acknowledge, signal DONE, enqueue next CP word, then admit replacement.
            slots[g.id % capacity] = tick + 4
            output++
        }
        tick++
    }
    trace.clocks = tick + 2
    return trace
}

function verify(s, program, count, lead, capacity) {
    const expected = Array(count).fill(0)
    const launches = Array.from({length: count}, () => new Map())
    const available = Array(count).fill(0)
    const admissions = Array(count)
    const writes = Array(count)
    for (let c = 0; c < s.clocks; c++) {
        if (s.admit[c] !== undefined) {
            const id = s.admit[c]
            if (id >= capacity && !(writes[id - capacity] + 4 <= c)) throw Error("No group credit")
            admissions[id] = c
        }
        if (s.fetch[c]) {
            const [id, pc] = s.fetch[c]
            if (!(admissions[id] < c)) throw Error("Group missing")
            if (program[pc] === "R" && (expected[id] !== pc || c < available[id])) {
                throw Error("Coordinate hazard")
            }
            if (launches[id].size >= 2 || launches[id].has(pc)) throw Error("No fetch credit")
            launches[id].set(pc, c)
        }
        if (s.issue[c]) {
            const [id, pc] = s.issue[c]
            if (pc !== expected[id] || c < available[id]) throw Error("Program order")
            expected[id]++
            if (program[pc] !== "-" && !(launches[id].get(pc) + lead <= c)) throw Error("Early read")
            launches[id].delete(pc)
            available[id] = c + 4
            const w = s.retire[c + 3]
            if (w[0] !== id || w[1] !== pc) throw Error("Retirement lost")
        }
        if (s.write[c] !== undefined) {
            const id = s.write[c]
            if (expected[id] !== program.length || c < available[id]) throw Error("Early output")
            if (id && !(writes[id - 1] < c)) throw Error("Output ordering")
            writes[id] = c
        }
    }
    if (s.retire.flat().length !== 2 * count * program.length) throw Error("Pair count")
}

function report() {
    const count = 4096
    for (const [name, program] of Object.entries(programs)) {
        for (const capacity of [4, 8, 12]) {
            const s = schedule(program, capacity, count)
            verify(s, program, count, 10, capacity)
            let run = 0, longest = 0
            for (const event of s.retire) {
                run = event ? run + 1 : 0
                longest = Math.max(longest, run)
            }
            const rate = count * program.length / s.clocks
            console.log(name, capacity, s.clocks, rate.toFixed(3), longest)
        }
    }
}

if (typeof module !== "undefined") {
    module.exports = {schedule, verify, programs}
    if (require.main === module) report()
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
