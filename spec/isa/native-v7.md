<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Native ISA v7 for the compact processor

This profile keeps the [v6 packed encoding](native-v6.md) and [two-word instruction queue](../microarchitecture/native-fetch-v6.md). It replaces the memory-backed operand stack, far stack handlers, implicit stack transactions and the old context-switch convention. It requires new microcode and a complete software rebuild.

## Image identification

| Input | Required value |
|---|---|
| Native file | C32N followed by bytes 07 00 00 00 |
| Microcode | C32U followed by bytes 04 00 00 00 |
| ELF object | e_machine 0xC032, e_flags 7 |
| Native assembly | .version 7 |
| Lisp module or band | MODULE_ISA 7 |

The compact loaders check each file header before its first payload word. A rejected native image keeps the CPU held. Retry with a valid image. The existing source name stack-v6.uasm describes the packed encoding. Its assembled output for this build has a v4 microcode header. Do not rename or retag an older binary to migrate it.

## Register access

There are 64 live operand positions at most. Zero denotes the current top. PUSH, POP, PICK, XCH, PUT, SWAP and ROT act on private registers. The full unsigned index must be less than live depth. The processor detects insufficient operands before overflow and before committing a write. At depth 64, XCH 63 and PUT 63 are legal. PICK 63 needs a 65th word and signals overflow. Register operations never perform implicit memory transfers.

DSP is a separate software-managed RAM pointer. WRCTX 0 consumes its pointer operand. Updating DSP or the bounds preserves the remaining live operands. The return stack uses explicit RAM transfers through RSP. CTX selector 20 supplies the live count to microcode. The public RDCTX selector range is unchanged. A CPU or DMA store to RAM cannot alter a live operand. Stores still invalidate overlapping instruction fetches.

## Explicit saves and calls

| Hex opcode | Name | Behaviour |
|---|---|---|
| 3B | SAVE | Store the complete live register file and a count on descending DSP. Clear the live count on successful completion. |
| 50 | RESTORE | Restore a saved file below zero or one return word. The total must fit in 64 positions. |
| 51 | EI_RET | Return via RSP and enable interrupts for a fresh continuation without an interrupt save frame. |

These operations each occupy a single short slot with a zero high byte. The protected stack-v6-mmu image also assigns `52` to SYSCALL, as the [protected profile](native-v6.md#optional-protected-cpu-profile) defines. The previous SPILL opcode has a different meaning. CALL and RET retain their encoding. Surround calls with SAVE and RESTORE when values must survive. Use IRET only with a matching interrupt frame. See the [microcode rules](../microcode/format-v4.md) for partial faults, stack limits and interrupt handling, and the [C and HolyC32 ABI](../abi/c-calling-v7.md) for fixed, variadic, indirect and record calls.

## Instruction timing

The [physical CPU bus](../../fpga/mister/csc-io.md) can accept a sequential RAM fetch on the completion edge of an eligible hit. A reply is available for admission beginning on the following edge. This preserves the single outstanding read and registered response. No MMIO or write transaction uses the continuation. Program timing must allow for cache misses, redirects, arbitration and explicit software saves. The emulator implements the private operand semantics. It does not reproduce fitted CSC or SDRAM cycle counts.
