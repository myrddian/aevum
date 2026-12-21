<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# C32U v4 and the private operand ABI

This document describes the compact processor's control image for native ABI 7. It amends the [microword format](format-v1.md), [packed native operations](../isa/native-v6.md) and [trap delivery](../isa/native-v3.md). The [hardware ports](../../archive/mister-builds/cpu-ports-68.md) define the implementation boundary.

## Container and microinstructions

A v4 file consists of the four ASCII bytes C32U, a little-endian 32-bit value 4, 4,096 little-endian 64-bit control words, and 1,024 little-endian 16-bit dispatch targets. Total size remains 34,824 bytes. Target 4,096 is unset. Readers reject older headers, invalid lengths, invalid words and targets greater than 4,096. Rebuild software together with the control image.

- A_ADDR 0–63 selects a fixed operand depth. A_ADDR 255 selects the full 32-bit decoded index. All other depth encodings remain invalid. DEEP, XCHG and indexed writes retain their operand and destination restrictions.
- Read CTX selector 20 with `PASS_M A20 CTX -> A5` to obtain the live count, from zero to 64 inclusive. Reading does not consume or allocate an operand. Writing selector 20 is invalid. This is a microcode-only selector. A normal A20 scratchpad read remains the installed RAM size in the native image.
- Index zero denotes the top before movement. An unavailable register or out-of-range index takes vector 1 before any change. A valid operation requiring a 65th word takes vector 2. At full depth XCH 63 and PUT 63 succeed, while PICK 63 overflows. The file has no RAM alias, far dispatch entry or automatic transfers.
- DSP is an explicit byte address independent of live count. Software stack bounds live in A14 and A15 in the native image. WRCTX 0 consumes its pointer operand. Writing DSP or the bounds preserves all other operands. STACKROOM checks available RAM below DSP and RSP as before. Its result push follows the ordinary 64-word capacity rule.

## Explicit frames

All three native opcodes below are ordinary short slots with a zero extension byte. Opcode 3B replaces the earlier implicit stack flush.

| Opcode | Mnemonic | Effect |
|---|---|---|
| 3B | SAVE | Write all live words and their count to descending RAM, leaving the file empty. |
| 50 | RESTORE | Reload one frame, placing any single live result above the restored words. |
| 51 | EI_RET | Pop a return PC from RSP and enable interrupts at the next admission boundary. DSP and operands are unchanged. |

Given initial DSP P and n live operands, SAVE stores the top at P−4, then successively older words at decreasing addresses. It stores n at P−4(n+1) and publishes that address as DSP only after the final store succeeds. A zero-depth SAVE stores one count word. For live words 4, 5 and 6, with 6 on top, the saved frame reads as follows.

| Address | Word |
|---|---|
| DSP | 3 |
| DSP + 4 | 4 |
| DSP + 8 | 5 |
| DSP + 12 | 6 |

RESTORE reads n at DSP, then reads the operands at increasing addresses starting at DSP+4. It advances DSP by 4(n+1). A live result is preserved above them. A caller can SAVE before evaluating arguments and RESTORE after CALL or CALLI. The callee consumes its arguments and returns zero or one word. Ordinary calls continue to place their return PC on the RAM return stack. Nested frames are independent.

A save requires an aligned DSP in RAM, at or below DS_BASE, with sufficient space down to DS_LIMIT. A failed save bounds check takes reason 2. A restore requires an aligned count address at or above DS_LIMIT and a complete frame below DS_BASE within RAM. A bad RAM extent takes reason 1. More than one incoming result, an invalid count above 64 or an excessive combined count takes reason 2. Capacity checks precede the first register mutation. In user mode of the stack-v6-mmu image, "in RAM" and "within RAM" mean within the 4 GiB user address space, and the page tables limit the frame ([ADR 0073](../../archive/adr/0073-user-mode-default-and-restartable-instructions.md)). Transfers use ordinary bus semantics. Failed transfers do not commit their associated pop or push. SAVE stores the count word first, then the operands from TOS down to the oldest. RESTORE loads the count, then the highest operand word, before its first pop. A frame spans at most two pages and these first two accesses touch both ends, so a translation fault leaves the operand file and DSP unchanged and a retry at PC repeats the whole instruction exactly.

## Interrupts and traps

Interrupt entry disables IE, pushes the interrupted NPC to RSP and performs SAVE before dispatching the handler. A full file needs 260 bytes of data-stack space plus the four-byte return address. IRET requires an empty live file, performs RESTORE, then returns and enables interrupts. A task may switch while suspended. Save both RAM pointers with its context. Fresh task entry or ordinary context return with interrupts enabled uses EI_RET, which requires no interrupt frame.

Trap delivery records the explicit RAM pointers in the existing trap frame and discards the failed continuation's operands before loading the handler stacks. It never needs to access the failed operand frame. An unhandled trap leaves live operands available for inspection. Earlier successful stores remain visible. This ABI assumes resident, trusted stacks. There is no protected privilege transition or resumable page fault protocol in this build.

Block instructions read operands directly from the private file. They retain source and destination range, descriptor, opcode, alignment and device checks. Accesses at addresses formerly used as operand homes are normal RAM accesses. Software must keep saved frames outside the ranges it overwrites.

## Verification

Run `sh fpga/test/compact/private.sh` with a built v4 assembler (or set MICROASM to its absolute path). The test executes the [native microprogram](../../microcode/native/stack-v6.uasm) on compact CPU RTL with delayed bus replies. It checks empty, full and nested frames, interrupt and trap entry at depth 64, return values, failed saves, bad frame sizes, EI_RET, ROT and multi-chunk transfers.
