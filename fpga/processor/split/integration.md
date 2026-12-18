<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Integrated CPU experiment 75

The compact CPU owns native admission, MIR execution and commit. The
[split units](README.md) sit entirely inside it. The CPU and CSC share the
[physical port](../../mister/csc-io.md) for instruction refills and dirty
data probes. Board pins and device links are unchanged. Architectural
state commits on the rising CPU edge at 32 MHz. Synchronous active-high
reset drops work.
The experimental build selects the native stack-v6 handlers explicitly.
Arbitrary control images use the original sequencer.

* CPU to cons32_native_pipe uses clk, reset, hold, first,
  ir[8], operand[32], live[7], tos[32] and nos[32] (115 bits total).
  first means the current MIR is the dispatch entry of ir. hold freezes
  both handshakes. The pipe owns speculative depth, never architectural
  storage. Its outputs (38 bits) are busy, issued, commit, pending,
  operation[2] and value[32]. busy inhibits MIR execution, issued advances
  dispatch, pending defers exceptional admission. commit selects the
  existing operand write port on this edge. operation is replace (0),
  push (1) or pop-and-replace (2). The CPU drains older work before
  executing an unsupported MIR, a depth fault or a divide by zero.
* The execution slice adds live[7], tos[32] and nos[32] to its original
  60 input bits (131 in, 48 out). Native mode uses the CPU instruction
  queue and IR in place of standalone F and D. Slot zero is the oldest
  live register. Only the top two committed values and the youngest
  producer of each reserved slot can supply operands. A missing source
  stalls issue. Short results can bypass an empty queue. Long results
  always reserve a slot. Standalone mode ties the new inputs low.
* cons32_fetch takes defer_event, abort_native and the registered bus address from the CPU (239 in,
  290 out). defer_event blocks IRQ, bad slot and fault consumption until
  older work commits. abort_native discards prediction on a CPU vector.
  The predicted PC selects the next pair of cache words. Resolution
  checks the real target, including the return address read from RAM.
  A wrong prediction cancels the outstanding fill. The generic profile
  retains its original two-word queue and sequential CSC reads.

## Dispatch and refill timing

The [dispatch port](../compact/cons32_dispatch.sv) has 49 input and 26
output bits. It accepts writes only through the CPU's existing checked
programming interface. In the split CPU, native opcode predecode indexes
a 256-bit copy of the missing flags in parallel with target lookup. Only
the target feeds the micro-PC and control store from the falling edge.
Native admission, cancellation and faults have a full CPU cycle.

Indexed micro-DISPATCH uses two rising edges before retirement. The first
captures the index and overflow. The second captures the target and missing
bit together. Host hold freezes advancement and a new MIR clears both
valid bits. The [dispatch tests](../../test/compact/dispatch.svh) check
the [example](../../../examples/dispatch.uasm) and programming changes.

The split bus updates its address on reset or when issuing a transfer.
Idle and cancelled requests retain the address with command and lanes zero.
Consumers must qualify the address with the command.

On a refill the cached front end installs the reply before requesting
another word. The CSC sequential continuation signal is tied low in this
profile. Only the uncached fetch unit chains reads on a reply edge.
Cache data selection runs in parallel with hit, protection and snoop
checks. Data becomes visible only when the corresponding checks pass.

## Split instruction and data access

The split CPU has a 2 KiB instruction cache with 64 sets, two ways and
16-byte lines. See the [RAM implementation](cache-ram.md). Each way has four word banks and per-word validity. A fill
merges into a matching way, then prefers an empty way or replaces the
least recently used way. Fetch reads the predicted word and its successor
together, even when a 48-bit instruction crosses a line or wraps from set
63 to set 0. Refill forwarding handles simultaneous reads and writes.
Each way selects its short or wide opcode in parallel with tag lookup.
The dispatch store samples the winning opcode on the falling edge.
The CPU still checks validity and execute permission before admission.

Hits in either local cache use no CSC request. Explicit data requests
win the registered port on a conflict. The [CSC reply](../../mister/csc-io.md#instruction-refills)
can supply the other words of an instruction line on the same edge.
The registered physical bus address identifies the fill. CPU stores and
aligned 16-byte DMA writes invalidate matching lines by tag. A straddling
store covers both lines. Other nonempty DMA ranges clear all valid bits.
A failed fetch can fault only at the architectural head, including a
required second word. See the [AFTERGLOW measurements](fetch.md).

For explicit memory operations the split CPU latches computed addresses
before translation. Microcode holds through this address cycle. A direct
top-of-stack address is already registered and skips the extra cycle.
Implicit return-stack accesses still use RSP. See the
[build 80 measurements](../../../archive/mister-builds/compact-80.md#simulation-and-cost).

The split CPU uses a 2 KiB write-back data cache. Its 512 direct-mapped
words have independent physical tags, valid bits and dirty bits. Four
banks support one aligned 16-byte CSC probe. The falling edge samples
the address. The following rising edge captures a hit, and microcode
consumes the response at the next active rising edge. See the
[response timing](cache-ram.md#microcode-response). RPOP uses RSP. Full-word
RAM stores, including return stack pushes, allocate without reading the
old word. Byte stores merge on a hit and use CSC byte enables on a miss.
MMIO, ROM, unaligned words and failed transfers cannot install data.
Stack bounds and control faults still apply.

A conflicting full-word store holds the old dirty word until its CSC
write succeeds, then replaces it on the acknowledgement edge. A read
miss may use the shared CSC cache without displacing a different dirty
word. This avoids thrashing on streaming copies with matching indices.
Instruction refills use the dirty copy when present. Local stores invalidate
matching instruction lines when the held instruction retires, before
another native instruction can consume them. The CPU and both DMA lists follow
the [CSC probe and handoff contract](../../mister/csc-io.md#write-back-coherence).
Cold reset discards cache state. Supervisor handoff drains dirty words
first. The standalone CPU retains a write-through configuration for
test benches without a coherent CSC.

For JZ the first handler word already tests and pops TOS. In the split
profile it also resolves the branch from that same TOS, writes the decoded
target to M5 and requests native dispatch on retirement. Stack faults,
holds and pending results retain the normal ordering. A wrong prediction
or missing target word can still delay the next dispatch.

For DIV with two live operands, dispatch reads the normal handler.
Its first edge reserves slot 0 and advances to the next instruction.
A following LIT reserves slot 1 without waiting for division. A store
waits for the quotient to pop and replace the top, then for LIT to
push. Only then can its MIR reach the existing CSC request register.
Neither speculative depth nor a completion tag crosses the CPU boundary.

## Profile selection

Use CONS32_SPLIT_NATIVE for the measured CSC profile. The board test checks
the control image before launch. The RTL assumes those handler semantics
and does not validate an arbitrary download. The ordinary compact simulation
and board build keep the generic sequencer by default. The split mode
accelerates LIT, DUP, ADD through ULT, shifts, single-result products,
DIV through MODU, NOT, JZ and signed relations. It preserves generic microcode
for all other operations, including MULW, explicit frame operations,
CALL, RET and device accesses. The generic multiplier and ALU remain
available alongside their native equivalents. No fitted area estimate
is implied. Architectural flags and scratch used inside microprograms
must be initialized by those microprograms.

The RAM and ROM fetch guard excludes the peripheral aperture and checks
both words of a wide instruction. The [integrated MMU](mmu.md) adds
protected user translation. The original fixed benchmarks boot in
privileged identity mode and do not include page-walk latency.

## Physical RAM profiles

The CPU, CSC and list engines keep 32-bit byte addresses at both capacities.
RAM_BITS selects the installed RAM range. It controls fetch eligibility,
prediction redirects, store snoops, the I-cache and D-cache tags, dirty
write-back addresses and the CSC tags for both scalar and burst replies.
The boot ROM keeps its own execute range. A 32 MiB build adds one tag bit
per I-cache way entry, D-cache word and CSC word (128 + 512 + 2,048 bits).
Only the [dirty probe tag](../../mister/csc-io.md#installed-main-ram-width)
widens across the CPU/CSC boundary. The cache capacities are unchanged.

- Run `sh fpga/test/compact/bus.sh` for both port inventories, isolation,
  CSC scalar and burst cases, fault retries and the default board regression.
- Run `sh fpga/test/compact/test.sh --fixed` with the caller-save guest
  toolchain for the default 16 MiB workload. Use `--ram32` for the
  dedicated 32 MiB [write-back guest](../../test/compact/writeback.c).
  It executes and patches code above 16 MiB, exercises DMA and retains
  dirty words at the corresponding low addresses. The test inspects both
  SDRAM chips after warm handoff. The guest uses a shortened cold clear.
- The standalone [SDRAM test](../../test/compact/psx_test.sv) with
  `-GFULL=1 -GRAM_BITS=25` checks the full 33,947,648-byte cold clear,
  the final 16-byte burst, the first out-of-range word, PCM and ROM.
  The guest leaves the top word alone because the reset stack uses it.

These are physical RTL simulation profiles. The default remains 16 MiB
of main RAM and 256 KiB of PCM storage. These guests use identity mode.
A full 32 MiB main RAM profile needs more than 32 MiB of SDRAM for PCM
and ROM. A 32 MiB OS boot, FPGA placement and timing remain unverified.
