<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Proposal for 64 private operand registers and a RAM stack

Build 67 measures the CSC under the existing ISA. This is a separate proposal for the next ABI. It affects native instructions, the compiler, microcode, kernel and emulator.

## Why change the abstraction

Today a register-sized operand has a home in RAM at DSP + 4 × depth. In the build 67 RTL test, 65 pushes produced one capacity write. The load of DSP that implements SPILL then evicted all 64 resident words. The interval from the first of those spill requests to the last acknowledgement was 384 C clocks, 12 µs at 32 MHz. The load and subsequent refill take additional time. This intentionally full example demonstrates a mechanism. It gives no frequency estimate for typical code.

The current rules are deterministic. The latency of a load depends on the history of stack operations even before the RAM cache, refresh and arbitration enter the picture. Treating the register contents as private removes that hidden dependency and the need to invalidate or merge them when DMA writes memory.

## Architectural state

- Give each running thread 64 × 32 bits of private operand state, a 6-bit top index and a 7-bit live count from 0 through 64. Logical operand n names physical slot (top + n) modulo 64. A push decrements top and increases count. A pop does the inverse. Require n < count and validate the full operand before narrowing. Never wrap the live count.
- SWAP exchanges operands 0 and 1. XCH n exchanges 0 and n. PUT n replaces n with the top and pops once. PICK n duplicates n by pushing. Resolve indices against the state before the instruction. XCH 63 and PUT 63 are legal at full depth. PICK 63 cannot succeed in a 64-word file because it needs a 65th destination. A full push raises a precise overflow before modifying anything. An invalid index raises underflow first. Preserve the operands for retry.
- The compiler can keep a fixed set of values below expression temporaries and adjust indices by the known expression depth. These are top-relative instructions. Stable absolute register numbers would require an extra addressing mode.
- Keep the frame pointer and RAM stack pointer separate from the register index. Calls, returns, saved values, address-taken objects, outgoing arguments beyond the calling convention and explicit spills use memory. Keep the existing A and M microcode scratch registers separate from the architectural operands.
- No register has a RAM address. A normal load, store, DMA snoop or cache miss cannot evict, refill or patch an operand register. Retain physical snoops for instruction fetch and any other actual memory clients.

## Compiler and ABI

Start with a caller-saved convention. Before a call the compiler places live-across-call values in explicit frame slots and leaves only the callee arguments in registers. A callee consumes its arguments and leaves its declared results. Reserve room for results. Pass excess arguments on the RAM stack under a specified layout. Calls to unknown functions and recursion then have the same bound as other calls. Leaf functions can use the whole file. Optimize the convention after measuring real code.

Track live depth and slot identity at each branch join. Require the same layout on all incoming edges, inserting moves or explicit frame loads and stores where necessary. Emit a peak register count per function including compiler temporaries. Verify that no path needs more than 64. Lower far PICK, XCH and PUT to frame operations at compile time. Hand-written assembly must adopt the new ABI. Tag binaries with a new ABI version and reject incompatible images.

## Protection, interrupts and switching

The CPU translates and checks each explicit RAM access before issuing a physical CSC command. A denied access cannot reach the cache, RAM or MMIO. Update the RAM stack pointer and operand count only on successful completion. Translation and protection must also cover fetches and return-stack operations. DMA list authorization is separate from CPU permissions.

An interrupt can arrive with all 64 registers live or an invalid user stack pointer. Enter the kernel using a privileged stack pointer and isolated scratch state. Freeze the user bank and use a separate kernel operand bank or a microcode save path that needs no free user register. Mask nested entry until safe. Capture the faulting PC and register metadata before any save. On a switch, save and restore live words through a kernel-owned, resident context area. All 64 words occupy 256 bytes plus metadata. Ordinary interrupts that resume the same thread can leave its bank untouched. Prevent reads of stale slots after switching.

Remove the old RAM-alias flush from SPILL and trap entry as part of the ABI transition. Replace it with explicit privileged context operations. A register save to memory is allowed only when software requests it. Do not demote a full register file to implicit backing storage.

## Verification before replacing the old ABI

1. Instrument the compiler and emulator for peak live depth, live-across-call words, spill/reload counts, stack memory bytes and context switches on boot, GUI, RAILBALL and AFTERGLOW. Compare total memory traffic and wall time, including call overhead.
2. Exercise depths 0, 1, 62, 63 and 64, index 0xffffffff, all stack operations, joins, recursion, varargs, address-taken locals, faults and interrupts at full depth. Assert zero CSC requests from register-only operations and from rejected accesses.
3. Compare CPU paths and area against build 67. Remove alias comparisons, automatic spill/fill control and stack DMA merge logic only when the new software is ready. Account for any kernel bank and context transfer mechanism in the same fit.
