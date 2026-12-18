<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 68 CPU execution ports

This compact MiSTer experiment implements the private register design in [the proposal](operand-registers-proposal.md). The microsequencer selects operands and consumes results. None of these local ports connects to CSC, DMA or devices. CPU, ports and CSC use the same rising edge at 32 MHz. A port is a module boundary and does not imply an additional pipeline stage.

| Unit | CPU to unit | Unit to CPU | Timing |
|---|---|---|---|
| ALU | op 4, l 32, m 32, position 5, width_minus_one 5 | value 32, flags 3 | Combinational. Valid for ordinary arithmetic, logic, shift and field operations |
| MULT | clk, clear, start, l 32, m 32 | valid, product 64 | Capture signed operands on start. Hold result until clear on reset, redirect or retirement. No second launch while valid |
| Operands | clk, reset, retire, operation 2, read_need 2, indexed, depth 32, destination 3, value 32 | tos 32, nos 32, deep_value 32, live 7, fault 2 | Combinational read and checks on the old state. Only a successful rising retirement edge changes state |

The three interfaces have 78/35, 67/65 and 75/105 bits respectively. All scalar controls are one bit. The multiplier returns a single full product. The CPU selects low, high or Q16.16 and forms flags. The ALU has no product inputs. The existing multiply operand capture is retained. RPOP supplies a multiplier operand on its single acknowledged read.

Within the file, each read port receives clk, enable, a 6-bit read address, the same 6-bit write address and 32-bit write data. Each returns a 32-bit asynchronous read. Each copy receives the same write on the rising edge. This is 46 input and 32 output bits per local read port. The copies serve NOS, indexed access and the next top after a pop. Only the head, count and top register govern visibility.

The operand file owns 64 private 32-bit words, a circular head and a live count. Operation 0 holds depth, 1 pushes, 2 pops and 3 pops twice. A normal destination 1 or 2 selects TOS or NOS after movement. Destination 3 writes the indexed slot before movement and 4 exchanges it with TOS. Destination 0 has no register write. The sequencer supplies a required read count from 0 through 2 and marks indexed reads and writes. Index 0 denotes the old top. An out-of-range index or insufficient depth reports fault 1. A full push reports fault 2. Underflow has priority. No mutation or data request occurs on a fault. A stall leaves the file untouched. Reset makes all slots inaccessible by clearing live. A push without a TOS write creates a zero.

The CPU owns DSP as an explicit RAM pointer. Changing it never discards registers. The return stack stays in RAM with separate bounds. DS_BASE and DS_LIMIT have no effect on private register operations. Read live count via PASS_M A20 CTX without a push. Fixed depth 63 is admitted. Runtime indices are checked as 32-bit values before slot selection. No far dispatch, RAM alias, stack snoop, automatic fill or spill remains in the compact core. CSC DMA writes still invalidate overlapping instruction fetches.

A and M are separate microcode scratch stores. A is read asynchronously from distributed storage to give the ALU the entire cycle, replacing the previous falling-edge read. The return stack, bus and dispatch remain distinct from the operand file. Bus ownership is idle, explicit access or instruction prefetch. A bus request holds all fields through waits. On completion errors the CPU vectors before any operand commit.

This changes the software ABI. Software must reserve register headroom, move live values to RAM explicitly and preserve interrupted state before using the register file. The previous native image is incompatible.
