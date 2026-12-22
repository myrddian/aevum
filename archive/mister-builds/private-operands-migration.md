<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Migration to 64 private operands

The compact CPU in [build 68](compact-68.md) is an RTL experiment. Existing binaries, native microcode, kernel context frames and emulator snapshots assume that an operand can have a home address in RAM. The existing production loaders still accept their previous image headers. Keep the experimental bitstream off production systems. All items below are migration work unless explicitly marked tested.

## 1. Freeze and version the interface

The [execution ports](cpu-ports-68.md) define top-relative access. At full depth XCH 63 exchanges the top and bottom, PUT 63 overwrites the bottom and pops once, and PICK 63 requires an unavailable 65th word and vectors to overflow. Reject indices at least as large as the live count before any truncation, and before checking push capacity. The count can be read at full capacity with `PASS_M A20 CTX -> A5`. Direct indexed access is a view relative to TOS. The compiler adjusts positions as it pushes and pops. The file has no memory base. DSP is explicitly writable and independent of the live count.

- Assign distinct versions for the changed microcode contract, native ABI and snapshots. Reject mixed images in [the microcode loader](../../fpga/mister/cons32_download.sv), [native loader](../../fpga/io/cons32_native_loader.sv), [native image definitions](../../native/image.odin), [ELF writer](../../compiler/elf_file.h) and [kernel ELF reader](../../kernel/elf.c). Update the boot tools and C32U generation together.
- Extend the compact version of [microcode validation](../../microcode/micro.odin) to admit fixed depth 63 and a read-only CTX selector 20. Keep 19 private. The raw [fixture](../../fpga/test/compact/register_program.py) tests the new words without relying on the old assembler. If a public count instruction is wanted, specify the pre-push count and its full-file behaviour. The privileged microcode read needs no public opcode.
- Retain an independent RAM frame pointer and return-stack checks. Replace code that relies on DS_BASE, DS_LIMIT or DSP to infer operand depth. DS_BASE and DS_LIMIT have no operand bounds function on the new hardware.

## 2. Emulator and microcode

- In `hardware/cpu`, update stack, stack_deep, units, list_bus, context, native_decode, microinstruction validation and snapshot handling. Preserve fetch and actual memory snoops. Keep only explicit memory transfers. Support exact fault priority and no register mutation on failed or waiting transfers. Save the live words and count in snapshots. Account separately for the 32 MHz guest clock and 16 MHz timer units.
- Remove the far dispatch handlers for PICK, XCH and PUT in [stack exchange](../../microcode/native/stack-exchange.uasm) and [frames](../../microcode/native/frames.uasm). Use DEEP with the full operand index. For ROT check depth 2 first and implement the permutation with local exchanges. Remove the old compensation push from the underflow handler. Verify rotation direction with three distinct values.
- Find the five A15 minus DSP tests and the block_operands routine in `microcode/native/block-*.uasm`. Prevalidate the required depth before reading DEEP.2, NOS and TOS. Retire checks for overlaps with former operand homes in block-entry, block-port and block-rect-entry. Preserve real memory ranges, MMIO and descriptor checks. Revisit STACKROOM and the Lisp paths.
- Retire the alias-based SPILL operation. An ordinary LOAD DSP cannot save anything. In [context](../../microcode/native/context.uasm) consume the argument of WRCTX 0 explicitly. Code previously relied on writing DSP or DS_BASE discarding register contents.

## 3. Interrupts, traps and switching

Interrupts can arrive at depth 64, with no free operand and an inaccessible user stack. Before using an operand, inhibit nesting and select protected, resident task storage through privileged scratch state. This requires a defined privileged entry mechanism before enabling untrusted contexts. Build 68 has no MMU or hardware kernel bank.

1. Save PC, flags, the RAM pointers and the operand count using scratch registers only. Preserve the interrupted state separately from handler temporaries. A full operand image is 256 bytes plus metadata.
2. Store TOS to successive addresses with `PASS_L Ax TOS POP STORE`. Advance after each success. A fault must preserve the uncommitted top. Record progress and handle a nested fault on independent protected scratch. Publish a complete frame only after the final successful save.
3. On restore, validate count at most 64. Start at the last saved word and load in reverse with `PASS_L Ax ZERO -> TOS PUSH LOAD`. Restore PC and interrupt enable last.
4. An IRQ may switch tasks. Attach each suspended image to its own task. In [codegen_context.c](../../compiler/codegen_context.c) separate initial task entry from interrupt return, remove the old OP_SPILL and explicitly consume any stashed pointer. Update kernel.h, slots.c, sched.c, trap.c and boot.c. Initialize a new task with count zero and identify the kind of continuation in the saved frame.

## 4. Compiler

Adopt a caller-save rule first. Before a call, materialize live-across-call values in frame slots with STL. After returning, preserve the result while reloading via LDL. Keep address-taken locals and ordinary call frames in RAM. Unknown targets, recursion, CALLI, helpers and inline assembly require the conservative rule.

- Use [gen_function](../../compiler/codegen.c) to run a mandatory final depth pass after SSA allocation, stack locals, loop rewrites and peepholes. Reuse [stack_locals_flow.c](../../compiler/stack_locals_flow.c). Require matching slot identities and live depth at joins, a declared return layout and a peak of at most 64 including temporaries. Resolve divergent edges with explicit moves or frame slots.
- Replace estimated caller and callee costs in value_guides.h and ssa_alloc_calls.c with correctness bounds. Optimize a known direct call only if retained depth plus proven callee peak is at most 64. Disabling stack locals alone does not bound nested expressions.
- Include indirect targets, hidden record result pointers and variadic counts in gen_call. Stage excess arguments, large records and variadics in caller-owned RAM **before** they could overflow. Specify the calling convention and adjust gen_prologue_args, gen_variadic_prologue, gen_push_record, startup, imports, HolyC and hand assembly.

## 5. Release tests

Test full-depth IRQ preemption and task resume, nested faults during partial saves, invalid restore counts, branches, recursive and indirect calls, variadic and record arguments over 64 words, stale slots, and DMA writes to addresses that used to back operands. Differentially check the new emulator against compact RTL on every edge. Rebuild microcode, boot stage, kernel, runtime, libraries and applications together. Run shell, GUI, Lisp and games, counting peak depth and software saves. The old C model's lockstep suite covers the legacy processor only.
