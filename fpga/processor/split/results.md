<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Split execution 75 · simulation results

[Execution contract](README.md) · [MMU integration design](protection.md) ·
[Verilator runner](../../test/split/test.sh)

These results precede integration. For the subsequent full CPU experiment,
see [build 75 application IPC](ipc.md). The bench models
decoded operands with a private 64-slot file. It omits instruction fetch
from memory, native stack mapping, full microcode and the physical CSC.
The predictor has its own testbench. The memory gate is a C model.
There is no Quartus fit or claim of 32 MHz timing closure.

## Arithmetic

Verilator 5.020 with assertions enabled. Launch is the edge at which X
accepts operands. Latency ends at the first possible commit edge, with
no older work or backpressure. The final column includes two front-end
registers and all completion and commit clocks.

| Stream | Launch to commit | Steady interval | 256 operations |
|---|---:|---:|---:|
| Dependent ADD | 1 | 1 | 259 |
| Signed less than | 1 | 1 | 259 |
| Independent low products | 3 | 1 | 261 |
| Independent signed divides | 20 | 19 | 4868 |

A single iterative radix-4 lane handles DIV, MOD, DIVU and MODU.
It can start a new divide while the previous result enters the queue.
The multiplier has two registered stages and forwards all three product
slices through one selected word. The execution queue retires one result
per clock. Equality, unsigned less than and three signed comparisons
have a single-operation path. The board experiment now maps native opcodes and falls back to microcode.

### Example dependency sequence

| Relative edge | Event |
|---|---|
| 0 | Start 100 / 3 into slot 2 |
| 1 | ADD 100 + 3 into slot 3 |
| 2 | Forward 103 into MUL by 3 |
| 4 | MUL fills its result slot with 309 |
| 5 | XOR consumes the two uncommitted short-path results |
| 19 | DIV fills the oldest slot with 33 |
| 20 | DIV commits and ADD can read its result |
| 21–24 | The remaining four operations commit in order |

One head-of-line dependency or a full queue stalls issue. With DIV at
the head, at most three younger results can accumulate. The model does
not skip a blocked instruction to find unrelated work. A separate test
aligned three simultaneous completions. Other tests covered repeated
writes to the same operand, backpressure, 26 flush offsets and all four
divide-by-zero traps. The arithmetic run compared 150835 responses,
including four traps, over 1029389 clocks using seed 75. The oracle uses
the existing C ALU for codes 0..15 and widened C arithmetic for division,
remainder and comparisons.

## Speculation

The RTL passed 100000 randomized lookups with concurrent training,
including aliasing and full-width addresses. For trace replay the caller
resolves each record immediately after prediction. The table measures
accuracy with that feedback schedule. A deeper integrated pipeline will
change the delay between lookup and training. No end-to-end MIPS or
workstation performance follows from these cycle counts.

| Emulated guest trace | Correct conditional next PCs | Correct return PCs |
|---|---:|---:|
| Window drag | 246613 / 288978 (85.34%) | 65453 / 67043 (97.63%) |
| AFTERGLOW | 463905 / 527247 (87.99%) | 243377 / 244418 (99.57%) |
| COPBLIT2 | 498732 / 569206 (87.62%) | 207829 / 208556 (99.65%) |
| RAILBALL | 560607 / 642352 (87.27%) | 136215 / 138753 (98.17%) |

## Protection and ordering

The CPU-side C model checked a user mapping, a privileged identity path,
page zero, missing and kernel-only pages, W+X rejection, independent high mappings
across a 4 GiB VA space, the final byte, 16 and 32 MiB physical
frame bounds, privileged physical MMIO,
speculative fetch poison, instruction continuation across a page boundary,
physical bus errors and map replacement after a canceled reply. The
execution bench used the RTL empty indication and fault completion to
control that model. A device store waited for DIV and ADD through 32
clocks of commit backpressure, then issued once. A preceding zero-divide
trap canceled a younger store. The local reset hid all 64 prior slot values.
A separate predictor reset test invalidated branch counters and return PCs.

The serialized memory policy deliberately trades potential overlap for
simple fault ordering. Test real CPU and bus coupling, including MMIO
stalls, snoops and interrupt restart, before adopting it. The sign and
digit selection path, forwarding network, queue arbitration and predictor
storage all need area and timing measurements.

## Reproduction

From the repository root, run the standalone tests with a C17 compiler,
C++ compiler, Python 3 and Verilator 5.020.

```sh
sh fpga/test/split/test.sh
```

Optionally pass the directory of local branch traces as the sole argument
for the four additional replay tests. Files window.bin, AFTERGLOW.bin,
COPBLIT2.bin and RAILBALL.bin contain six little-endian 32-bit fields per
record. They are clock, instruction number, low 24 PC bits with opcode in
the high byte, decoded target, observed next PC and byte length with taken
in bit 8. This trace packing applies only to the low-memory guest samples.
The RTL ports keep full addresses. The suite checks elaborated port names,
directions and bit counts against the contract.
