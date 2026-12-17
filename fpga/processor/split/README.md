<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Split execution experiment 75

[Integrated CPU](integration.md) · [Application IPC](ipc.md) · [Fixed-work benchmarks](fixed.md)

The sections below describe standalone mode. The board simulation selects
the integrated mode through CONS32_SPLIT_NATIVE.
Use a 32 MHz target for later fitting. Each block samples the rising clock.
All reset and flush signals are synchronous. No chip or device pins change.
The bench provides predecoded arithmetic operations and logical slots
0..63 in place of the native stack decoder. A private register array stands
in for the operand file. Initialize a slot by issuing a literal before use.
Flags and data commit together. There are no memory, MMIO or control store
operations here. The branch unit is a separate experiment.

## Execution boundary

| Port | Direction | Bits | Source or consumer |
|---|---|---:|---|
| clk, reset, flush | in | 3 | Host clock and control |
| live, tos, nos | in | 7, 32, 32 | Architectural depth and committed operands, tied low in standalone mode |
| in_valid, in_ready | in, out | 1, 1 | Source holds request until accepted |
| op, lhs, rhs, dst, imm | in | 5, 6, 6, 6, 32 | Decoded operation, operand IDs, result ID, immediate |
| out_valid, out_ready | out, in | 1, 1 | Consumer accepts oldest result |
| out_dst, out_value, out_flags, out_fault | out | 6, 32, 3, 4 | Destination, value, C/N/Z, trap number |
| empty | out | 1 | Host drain indication |

cons32_split_exec has 131 input and 48 output bits. These are internal connections. No physical or virtual FPGA pin assignments. Reset discards
all work and invalidates the register file. Flush discards all unretired work
while preserving committed slots. Neither edge accepts a request or commits.
A response is stable under backpressure until accepted, reset or flush.
Fault 9 leaves operands intact, waits for older writes and cancels younger
work on acceptance. The caller restarts at a known committed boundary.

F captures a request. D holds it until its source slots and execution unit
are ready. X may launch one operation per clock. C retires one completed
operation per clock in order. Four ordered result slots carry destination,
completion, flags and value. A younger write hides an older write to the
same slot for forwarding only. The older write must still retire. A full
queue can reuse an entry on the same edge that retires it. The divider has
one outstanding request. An unissuable instruction stops younger issue.

Operations 0..15 use the compact ALU codes. 0 copies lhs, 1 loads imm.
12 and 13 use imm[4:0] for position and imm[9:5] for width minus one.
11, 14 and 15 select signed product bits 31:0, 63:32 and 47:16.
16..19 are DIV, MOD, DIVU, MODU. 20..24 are EQ, ULT, LT, GT, LE.
The selector is internal and does not extend the ISA. Other encodings are
reserved. Signed division truncates toward zero and INT_MIN / -1 wraps.
The first issue edge starts an operation. A normal ADD can commit on the
following edge. MUL and DIV can complete while a younger ADD also finishes.
Each completion writes its own reserved slot. A younger result can forward
before it retires. For example, DIV into slot 2 followed by ADD into slot 3
can feed an XOR from 3 while slot 2 is unavailable. A read of 2 must wait.

## Internal boundaries

All execute units receive operands from the issuer. Only the queue consumes
their results. Queue tags identify a reserved slot and never leave the block.

* Existing cons32_alu takes op[4], l[32], m[32], position[5],
  width_minus_one[5] and returns value[32], flags[3] combinationally.
  The boundary stays at 78 in and 35 out.
* cons32_split_mul takes clk, clear, start, tag[2], mode[2], x[32], y[32]
  (71 in) and produces done, result_tag[2], value[32] (35 out).
  Start accepts every clock. Mode 0 is low, 1 high and 2 Q16.16.
* cons32_radix4 takes clk, clear, start, tag[2], signed_mode, modulo,
  x[32], y[32] (71 in) and returns busy, done, result_tag[2], value[32]
  (36 out). Accept only when idle. The issuer handles zero before launch.
  Clear cancels all pending results in each unit. A done pulse always
  has a guaranteed slot and requires no return handshake.

## Decode predictor

cons32_predict has 119 inputs and 32 outputs. Inputs are clk, reset,
pc[32], opcode[8], wide, target[32], resolve, resolved_pc[32],
resolved_opcode[8], resolved_wide, taken and clear_stack. The host provides
the current decoded instruction and one older, resolved instruction.
Prediction is combinational on pre-edge state. The only output is
next_pc[32]. Sequential length is 2 or 6. Direct JMP and CALL use the
decoded target. JZ uses 256 two-bit counters indexed by pc[8:1].
Reset initializes them weakly not taken. CALL and CALLI push their full
sequential byte address on resolution. RET and EI_RET pop on resolution.
The circular stack keeps eight return PCs. Clear_stack invalidates them
at a context boundary and wins over push/pop. Empty returns, CALLI and
JMPI predict fallthrough. The caller must verify every actual target and
flush wrong-path work. No prediction replaces the architectural stack
read. The unit trains only on resolved, non-squashed control flow.
