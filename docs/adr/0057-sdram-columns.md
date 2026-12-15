<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0057. Issue two explicit SDRAM columns per compact word

On the 128 MiB MiSTer board, 44a and 44b returned `248E248E` for
the first kernel word `248E10FE`. Reading `1234ABCD` through the PCM
sample port returned `12341234`. The same failure after CPU cache
eviction and on the separate PCM port points to the shared SDRAM path.
Moving the first capture earlier inside the controller in 44b did
not restore the word. We have no pin trace to distinguish a write
fault from a read fault in those builds.

This amends the burst sequence in [0052](0052-sdram-capture.md).
Keep the [ordered slot and cache](0051-compact-sdram.md), CPU bus,
PCM interface, pin mapping and clocks. Program both chips for sequential
BL1, CL2 with mode word `0x020`. For a single aligned CPU or PCM word,
accept one request and select the chip for a NOP before ACTIVATE.

| Controller step | Pin operation or internal action |
|---|---|
| 1 | Activate the selected bank and row. |
| 3 | Read or write the even column with A0 and A10 low. |
| 5 | Read or write the next column with A0 and A10 high for auto-precharge. |
| 7 | Save the first read sample or finish the write recovery interval. |
| 9 | Combine the second read sample with the saved low half and publish once. |

Commands launch on odd 128 MHz ticks. The 64 MHz pin clock rises on
even ticks. Each read uses the pad sample immediately preceding its
save step. For writes, the two commands carry independent DQM pairs.
Prepare the output enable at steps 2 and 4. This keeps the state and
refresh decode away from the replicated output-enable registers.
No additional timing exceptions are required by the protocol.

44c read both test words correctly on hardware and reached the shell.
Its direct output-enable decode missed setup. The registered version
keeps the same command schedule. The compact memory regression checks
both columns, high-column auto-precharge, masked writes, cache misses,
refresh, cancellation and PCM reads. Use distinct halfwords in PCM
readback tests so a duplicated beat fails.
