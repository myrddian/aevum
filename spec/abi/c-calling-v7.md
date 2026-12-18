<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# C and HolyC32 calling convention for native ISA v7

This supplement replaces the call, variadic, operand preservation and context rules of the
[v1 convention](c-calling-v1.md) for [native ISA v7](../isa/native-v7.md). Scalar widths,
canonical extension, record layout, frame offsets and hidden result buffers carry forward.
Recompile the kernel, libraries, applications, hand assembly and Lisp modules as a set.
The compiler emits C32N version 7, ELF e_flags 7 and assembly with `.version 7`.
An old binary can encode a different operation at opcode 0x3B.

## Register file and RAM

The CPU has 64 private operand registers. The current top is depth zero. An ordinary push,
pop or exchange leaves DSP unchanged. Loading or storing memory at a stack address never
reads or changes a register. A push past 64 or access beyond the live count traps.

DSP addresses the descending RAM area for explicit saves. DS_LIMIT is the low bound and
DS_BASE the empty pointer. RSP separately addresses the descending return stack for return
PCs, frame pointers and local storage. A normal callee balances DSP, RSP and FP and preserves
the task's stack limits and IE. Interrupts may use the free space below both RAM pointers.

## Calls

A callee starts with only its input words live. The caller saves any surrounding expression
values before preparing arguments. Only calls with no surrounding operands can omit the save.
This rule includes indirect calls, recursive calls, foreign bridges and compiler helpers.

An SSA caller stores only values live across this call in private FP-relative slots.
One set of slots serves all calls in the function, sized for the largest live set.
An argument also needed after the call gets one saved copy. Inputs already evaluated
in registers can move into argument positions without another memory transfer.
A value already held in a frame slot needs no additional save. Dead register positions
can be discarded or reopened without a RAM read. The callee never needs a summary
of its caller or its callers' register use.

The expression backend uses SAVE and RESTORE around argument evaluation.
SAVE transfers the live count and exactly that many words. Inactive positions in the
64-register file incur no memory traffic. The compiler omits a save pair when there
are no surrounding operands to preserve. It can keep initialized, unaliased scalar
locals in registers across a call-free loop and write modified values back at the
exit. The temporary register allocation ends before a subsequent call.

1. Push the hidden result-buffer pointer first when returning a record.
2. Pass the arguments using the representation in the table below. Count a scalar as one word
   and a record of size S bytes as `ceil(S / 4)` words. Exclude the hidden result pointer.
3. Execute `CALL`, or push the target address last and execute `CALLI`.
4. The callee consumes all inputs. On return it leaves zero words for `void`, one canonical
   scalar word for a scalar, or the original result-buffer pointer for a record.
5. Restore the saved words under the result using frame loads or the matching RESTORE.

| Signature | Words after the optional result pointer |
| --- | --- |
| Fixed, at most 16 argument words | Arguments in source order, record word zero first |
| Fixed, over 16 argument words | One pointer to the complete argument block |
| Variadic, including calls with no optional arguments | One pointer to the complete argument block |

The 16-word threshold reserves space for expression evaluation. For example, a function
with 17 scalar parameters receives one pointer. A function with 16 scalar parameters
returning a record receives 17 registers. A call through an incompatible or non-variadic
prototype to a variadic definition is unsupported.

### Argument block

The caller reserves a 4-byte-aligned area in its own frame for the duration of the call.
Arguments occupy consecutive words in source order. Scalars are canonical 32-bit words,
including narrow integer types. Records are by-value copies padded to a whole word. The
callee copies named arguments to its own parameter slots. An assignment to a parameter
cannot change the caller's original object.

`va_start` points just past the named words. `va_arg` advances by the rounded word size and
`va_copy` duplicates the cursor. There is no variadic count word or dynamically extended
callee frame. The caller's block goes out of scope with its frame. Keeping a pointer to the
block beyond the call, or reading beyond the actual arguments, is unsupported.

### Save image

Given live operands A, B with B on top and DSP initially D, `SAVE` leaves the register file
empty and writes this image.

| Address | Value |
| --- | --- |
| D - 12, new DSP | 2 |
| D - 8 | A |
| D - 4 | B |

An N-word save consumes `4 * (N + 1)` bytes, including a count word even when N is zero.
`RESTORE` requires zero or one live result and a combined depth at most 64. In the example
above, a result R yields A, B, R with DSP restored to D. A caller needing a result at depth 64
must first move at least one other word to a frame slot. No native call implicitly saves or
restores operands.

## Interrupts and task switches

Interrupt microcode saves the interrupted PC on RSP and an operand image on DSP before
entering the handler with an empty register file. Budget up to 260 data bytes and four return
bytes for entry itself, plus handler frames and any explicit saves. A C `__interrupt void`
handler leaves no result. `IRET` restores the operand image, pops the PC and enables interrupts.

The compiler's switch builtin saves the surrounding operands before it evaluates its two
pointers. The saved DSP in context word zero therefore points at the save count. The saved RSP
points to a return PC that leads to the matching `RESTORE`. A switch made inside a handler
saves a second image above the interrupt image. The resumed handler eventually uses `IRET`
to recover the interrupted execution.

A fresh task starts with DSP equal to DS_BASE and its entry PC at RSP. The switch returns
through `RET` for disabled interrupts or `EI_RET` for enabled interrupts. Both take a PC from
RSP without reading an IRQ image. A fresh task has no suspended caller or matching restore.
A trap recovery continuation uses a fresh task context. The previous operands are abandoned.
Writes to DSP and DS_BASE via `WRCTX` consume the supplied word and leave other operands alone.

## Code generation and limits

- The compiler emits explicit saves for calls and splits deeply nested value expressions
  every 12 recursive expression levels. This heuristic leaves extreme expressions and inline
  assembly without a formal maximum-depth guarantee.
- Register allocation treats save boundaries as barriers. Functions containing them can stay
  on the frame-based path even when SSA is enabled. After allocation a control-flow pass counts
  logical depths, subtracts enclosing saved words and removes matched empty saves. It leaves
  saves intact in functions with pinned instructions or when it cannot prove the joins,
  return depths or call inputs. A proven physical peak over 64 is a compile error. Loop-local
  caching rejects loops containing calls or saves and requires space for its extra word.
  The empty-save optimization provides no overflow fallback. Hand assembly must balance its own calls and branches.
- Large argument blocks and record temporaries consume caller frame space. Recursive calls
  and interrupts still need room in both RAM areas. There is no whole-program stack sizing
  guarantee. Unbounded recursion and insufficient RAM stack space can trap.
- A generated framed Lisp block uses its spare process word at FP - 8 to stage the computed
  value before loading the destination arguments for the slot-write bridge. Tail bridges
  forward only their arguments. A Lisp device invocation passes up to eight scalar arguments
  and returns the single word from its target.

The [private operand fixture](../../tests/compiler/programs/private_operands.c) exercises
recursion, indirect calls, deep expressions, large records and variadics. The
[adjacent stack fixture](../../tests/compiler/programs/switch_adjacent_stacks.c) checks empty
and live saves. The [fresh task fixture](../../tests/compiler/programs/switch_fresh.c)
checks an interrupt pending on the first enabled return.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
