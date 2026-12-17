<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0067. Price compiler memory traffic for private v7 operand registers

## Decision

Use a weight of 20 for both loads and stores, including frame accesses. A promoted
local uses the register price. Cap both local allocators at 32 positions subject to
temporary depth, physical capacity and instruction reach. These weights guide code
selection. They do not change simulated timing.

For the [v7 ABI](../../spec/abi/c-calling-v7.md), this updates the buffer estimates
in [0035](0035-value-model.md) and the candidate guard in
[0036](0036-ssa-optimiser.md). A callee receives only its arguments. Older operands
cannot automatically spill. Explicit saves transfer the live words and a count.
The estimated round trip adds ten microsteps per transferred word to the memory
weights, based on the build 75 save and restore traces.

## Consequences

Attempt SSA on ordinary compiler-generated calls after proving the original
boundaries. Recheck call inputs, return depths and the physical peak after lowering.
Keep the original code when a new live prefix would violate isolation or a deep
expression needs its original split. The report distinguishes this case with
`step4 boundary`. Context operations, handwritten code, variadics and interrupts
retain their existing protections.

Compare both legal candidates after the frame allocator has had its opportunity to
promote loop locals. Use the same loop weights throughout and retain the 1.5 percent
tie band. A sequence of validation branches can all succeed in one iteration.
Compounding a discount at each exit obscured the cost of a call near the end.

Inlining remains opt-in. On build 75 the v7 compiler alone still produces three
frame reads and one frame write per bitmap iteration. The independent
[register-preserving proposal](../../spec/abi/c-calling-registers-draft.md)
addresses that restriction. Its hand-written test results are separate from
the v7 compiler measurements.
