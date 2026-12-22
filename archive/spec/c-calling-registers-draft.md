<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Proposed C and HolyC32 register-preserving calling convention

**Archived experiment.** The compiler uses [v7 caller-owned registers](../../spec/abi/c-calling-v7.md).
The shared-prefix proposal below is retained for comparison with the
[short RTL benchmarks](../../fpga/processor/split/fixed.md).
This document proposes an ABI revision on the [v7 instruction set](../../spec/isa/native-v7.md).
The suggested ABI number is 8. No opcode, microcode or FPGA change is a prerequisite.
The initial scope is trusted code in one protection domain.

## The call contract

A call consumes its arguments, produces its result and preserves all older live operand
registers in order. An argument passed by value belongs to the callee. A caller that
needs the value later keeps one copy below the arguments. Only the compiler knows
which source variable a register holds. No argument count or register mask goes on
the bus.

Diagrams use bottom to top order, with the top at the right. P denotes the complete
sequence of older live values. It can include callers several levels up.

| Boundary | Before | At entry | After return |
| --- | --- | --- | --- |
| Direct scalar | P, a, b | P, a, b | P, result |
| Indirect scalar | P, a, b, target | P, a, b | P, result |
| Void | P, arguments | P, arguments | P |
| Record result | P, address, arguments | P, address, arguments | P, address |
| No arguments, scalar | P | P | P, result |

At entry the final argument word is depth 0. For N input words, input j in source
order is at depth N−1−j, counting j from zero. There are no permanently numbered
argument registers. An absolutely numbered register would change meaning when an
older caller keeps a different number of words live.

* The callee may consume, overwrite and reorder its inputs and temporaries. It must
  never read, exchange, overwrite or drop an older word. The only exception is
  opaque preservation of the entire live file with a balanced SAVE and RESTORE.
* The callee balances FP, RSP, DSP, stack bounds and interrupt enable as in v7.
  [CALL and RET](../../microcode/native/core.uasm) transfer the return PC via RSP.
  [CALLI](../../microcode/native/frames.uasm) also consumes its target. Neither
  operation establishes an operand frame. A frame-based callee may still use ENTER.
* Preserve v7 scalar extension, record layout and argument order. Up to 16 fixed
  argument words use registers. Append the words of each record in increasing
  offset order. For more than 16 words or any variadic call, pass one pointer to
  the caller-owned argument block, with the v7 lifetime and va_list rules. A hidden
  record-result pointer precedes either form and is outside the threshold. Thus
  the largest direct input is 17 words. CALLI needs room for one additional word
  before entry. A scalar or record-pointer result uses one word. Void uses none.
* Treat calls as memory clobbers according to the existing alias and side-effect
  rules. Preserving a pointer does not preserve the value it points to. Address-taken
  objects, volatile accesses, device reads and shared state keep their C semantics.

## Optional frame-pointer convention

Every ordinary function can use the existing frame prologue and epilogue, including
a leaf. A function that calls another function can still be frameless. Frame setup
and argument placement are independent decisions.

The model combines the stable FP chain of [x86 ENTER and LEAVE](https://docs.oracle.com/cd/E19620-01/805-4693/instructionset-70/index.html)
with the distinction between volatile and preserved values in [MIPS calling conventions](https://www.cs.cornell.edu/courses/cs3410/2012sp/lecture/14-calling-i.pdf#page=10).
[SPARC register windows](https://docs.oracle.com/cd/E26502_01/html/E28387/gentextid-2715.html)
let a callee work with incoming arguments separately from the caller's locals.
Here the compiler establishes that separation using verified depths within one file.
CONS-32 SAVE actually transfers operands to RAM, so it is inappropriate as a
routine frame prologue.

Let S be RSP just before CALL. The stack grows toward lower addresses.
[ENTER and LEAVE](../../microcode/native/frames.uasm) use this layout.

| Address after ENTER m | Contents |
| --- | --- |
| FP + 8 = S | Boundary of the caller's return-stack allocation |
| FP + 4 = S − 4 | Return PC written by CALL or CALLI |
| FP = S − 8 | Previous FP written by ENTER |
| FP − 4 | First local word if allocated |
| RSP = FP − round_up_4(m) | Low end of this function's reserved area |

ENTER saves the old FP and allocates space. It neither consumes arguments nor
copies operands into RAM. No parameter has a mandatory home slot. Assign fixed
negative FP offsets to objects that need addresses, actual frame-resident
variables, argument blocks and any required staging. Reuse a slot only for
nonoverlapping lifetimes. A nested call pushes below the allocation. Do not
store live data below RSP. DSP continues to address explicit operand images.

On every normal return, reduce the owned registers to the prescribed result,
balance any explicit saves, execute LEAVE if framed and RET exactly once.
LEAVE restores the previous FP and sets RSP to the saved PC. RET consumes that
PC, restoring RSP to S. Neither operation removes a register argument for the
callee. Tail calls must perform equivalent cleanup before transferring control.

* **Frameless** — use RET directly when all owned values fit and no local
  needs a RAM address. FP remains the inherited pointer. Do not use it for
  this function's locals.
* **Framed** — use ENTER m and LEAVE when frame storage is needed. For example,
  a function receiving x and returning x + 35 through an address-taken local
  can use the following code. The verified helper takes one pointer and returns
  void. The register holding x stays live underneath that pointer.
* **Backtrace build** — retain the existing `--frames` option. Use ENTER 0 and
  LEAVE even for a function with no locals. The FP chain links all framed
  functions. Optimized code needs unwind information or a debugger that knows
  which entries omitted their frames. Never assume FP identifies a frameless
  activation.

```asm
framed:
    ENTER 4
    LEAL -4
    CALL write_local
    LDL -4
    ADD
    LEAVE
    RET

write_local:
    LIT 35
    SWAP
    STORE
    RET
```

The only local read here consumes a value produced through the pointer.
For an ordinary `return x + 35`, the entire body is `LIT 35`, `ADD`, `RET`.

## An example that keeps the call

For `lisp_bitmap_has(words, i)`, keep i live and duplicate it only for the argument.
The helper uses the same compiled body as in the v7 run.

| Operation | Live file above any inherited words |
| --- | --- |
| Start iteration | i |
| DUP, JZ exit | i |
| LIT words | i, words |
| OVER | i, words, i |
| CALL lisp_bitmap_has, on return | i, boolean |
| DROP | i |
| LIT 1, SUB | i−1 |

If an accumulator precedes i, replace DROP with PICK 2, ADD, PUT 2 to accumulate
the returned boolean. The helper cannot see either preserved value through a legal
operand of its own. A loop counter needs no frame slot here. The return PC still
incurs a stack write and read, and the bitmap word still requires a data read.

## Proving that 64 words suffice

Use a 32-word public entry guarantee as the initial design point. Every conforming
public function accepts **zero through 32 older live words**, in addition to its
declared inputs. This is a guaranteed capacity, not a fixed physical partition.
A function can use more of the file when the compiler proves the actual bound or
when it explicitly saves the older words. The local allocation cap of 32 is a
separate policy. Neither number authorizes an overflow.

The compiler verifies the final instruction stream with an abstract stack whose
initial contents are only the input words. Keep a bound B on older, inaccessible
words. Initially B is 32 for public and address-taken entries, and zero at a fresh
task root. At every instruction with d owned words, prove B+d ≤ 64. Include
transient DUP, PICK, result formation, indirect target setup, argument evaluation,
edge copies and any temporary inside a native instruction. A read or write of depth
k requires k < d even when B is positive. Every join must agree on the logical
stack, ownership, saved regions and result convention.

For each call, let L be the number of live words the current function retains below
the arguments. T is 1 for an indirect call and 0 for a direct call. A and R are
the input and result counts. Prove all three conditions.

1. B + L + A + T ≤ 64 before transfer, including the peak while forming arguments.
2. B + L ≤ the target's certified older-word capacity.
3. B + L + R ≤ 64 on return.

Use 32 for function pointers, imported functions and independently replaceable
targets with a matching ABI. A direct call to a fixed, verified implementation
can use a larger capacity. Compute its limit from the minimum of 64 minus each
owned peak and each target capacity minus the retained words at that call.
Account separately for regions after an explicit SAVE where B is zero. A leaf
using at most six words including inputs can therefore accept 58 older words.
Missing optimization metadata never licenses a larger capacity. A private entry
with a smaller capacity needs a conforming wrapper before its address can escape.

Examples with B = 32 and one locally retained word illustrate why both checks
matter. A six-word leaf fits at 39 total. An unknown conforming target only
promises 32 older words, so 33 requires a save or a different placement.
A caller at a fresh root can keep 32 words across the same indirect call.

### When the bound fails

First close dead positions, shorten temporary lifetimes, move a cheap constant
or address to its point of use and consider a different register assignment.
If that fails, select an explicit boundary in the caller.

1. Save before forming the arguments when they can be produced independently.
   Otherwise stage only the required argument values and indirect target in
   private frame slots, consuming them in reverse order. Preserve evaluation
   order and evaluate side effects exactly once. Never save the outgoing arguments
   and then try to PICK them from the emptied file.
2. SAVE the complete live prefix, including any inherited words. It writes
   one count and the live words to DSP. Record a suspended abstract stack. Set
   B and d to zero. Reload or form only the outgoing inputs and target.
3. Execute CALL or CALLI. RESTORE places the saved sequence below the zero or
   one result. Restore the previous bound and verify the combined depth. The
   transfer costs exactly 4 × (saved words + 1) bytes in each direction.
   Nested saves follow last-in-first-out order.

A function whose own peak exceeds its guaranteed room can consume its inputs
into frame slots on entry, save the inherited sequence once, run with the full
file and restore at each normal exit. A zero-word inherited sequence still needs
a count when its length is unknown. Only omit a save pair when the physical
prefix is proven empty or the entire region is proven safe without it. A local
depth of zero alone does not establish that the physical file is empty.

Treat recursive groups as a unit. Start with the public guarantee, choose explicit
boundaries on cycles that accumulate live words, then verify every edge. A tail
transfer may forward the inherited sequence unchanged after removing the current
function's owned values, balancing its frame and checking the target and result
contracts. Never tail-transfer past an outstanding RESTORE. No proof may depend
on an assumed recursion limit. Exhausting a RAM stack remains a checked failure.
These are deliberate software transfers. Hardware never spills on a push.

## Compiler and linker

1. Represent a call as ordered SSA input values, optional target, result and a
   memory effect. Keep the mapping of every live value to its current position,
   frame home or rematerialization recipe. Values live across a call interfere
   with the outgoing arguments. Reuse a dying input already in place. Duplicate
   one that survives. Resolve argument permutations with PICK, XCH, PUT and SWAP.
   A C parameter needs a home in RAM only when required by its uses or placement.
2. Model the unknown inherited sequence symbolically in both SSA and frame
   lowering. Record A, R, convention, bound and argument order per call. Validate
   each RET against the signature. Reject operations reading below the owned
   region, unknown assembly effects, invalid branches and unbalanced returns.
   Treat a call as a memory barrier where required, not an allocation barrier.
3. Price both legal candidates after shuffles, frame setup, loop promotion and
   save insertion. Use 20 each for memory loads and stores, including frame
   traffic. Charge an explicit save pair for both transfers of the count and
   every saved word, microcode overhead and staging. An ordinary register-
   preserving call has no per-word save charge. Keep return-PC traffic separate.
   Retain the 64-word capacity as a hard constraint regardless of cost.
4. Recheck after the final peephole and any linker relaxation. Store the ABI tag
   and any stronger verified capacity with the exact definition and signature.
   Bind a stronger proof only to a non-interposable final target. Use conservative
   public calls before linking, or generate a compatible thunk when a target
   changes. Reject an invalid proof before loading. Branch layout must never
   silently invalidate a capacity assumption.

## System boundaries and migration

* Use a new calling-convention tag independent of ISA encoding. Specify the
  object, archive, executable and module encodings before rollout. Reject mixed
  unmarked objects by default. Keep v7 binaries runnable as complete v7 systems.
  A v7-to-new adapter enters with just the input words. The reverse adapter
  stages the inputs, isolates the prefix, invokes v7 and restores under the
  result. Function pointers crossing the boundary must name the appropriate
  adapter. A raw address alone does not describe its convention.
* Rebuild or wrap compiler runtime helpers, hand assembly, Lisp bridges, startup,
  callbacks, shared libraries, kernel exports and device entry points. Validate
  the signature and convention when binding a target. A malformed function
  pointer remains a program error. Native stack observers and context operations
  require an explicit contract or an isolated bridge.
* Interrupts keep the [v4 entry protocol](../../spec/microcode/format-v4.md). Save the
  actual live file, including all older words, before entering the empty handler.
  Reserve up to 260 bytes on DSP plus four on RSP for entry, in addition to
  handler and nesting requirements. IRET restores the complete file. A switch
  preserves the outstanding save chain and the resume PC. Fresh task entries
  have no inherited words. Traps retain current terminal-fault semantics.
* A software convention does not isolate untrusted code. A user/kernel or
  protection-domain crossing must switch to trusted stacks, isolate the live
  file and marshal approved arguments. Do not expose a privileged prefix to a
  user target. This proposal does not add resumable fault handling.

## Evidence and acceptance tests

Build 75 RTL was run with a hand-written caller and the same compiled bitmap
helper, with inlining disabled. Fixed work is the difference between runs of
220 and 20 iterations. All versions execute 200 additional real helper calls.

| Caller | CPU clocks | Native instructions | LDL / STL | Peak live words |
| --- | ---: | ---: | ---: | ---: |
| v7 frame counter | 12,811 | 6,400 | 600 / 200 | 6 |
| Counter below arguments | 10,206 | 6,000 | 0 / 0 | 7 |
| Counter plus running sum | 10,208 | 6,400 | 0 / 0 | 8 |

The bitmap contains alternating bits. The checksum runs returned 10 and 110.
This establishes feasibility on the current core. It does not validate a new
compiler or measure application speed.

### Register preservation checks

Additional hand-assembled RTL tests filled the older positions with distinct
words and compared every word after return. Each test halted with one success
word. The recursion case evaluated the sum from 9 down to zero.

| Test | Older words at test entry | Peak live | Explicit save pairs |
| --- | ---: | ---: | ---: |
| Direct bitmap helper | 32 | 38 | 0 |
| Indirect bitmap helper | 32 | 38 | 0 |
| Direct outer function calling an indirect helper | 30 | 37 | 0 |
| Six-word helper at the exact limit | 58 | 64 | 0 |
| One word beyond that limit, explicitly isolated | 59 | 61 | 1 |
| ENTER 4, address-taken local, nested void call, 7 + 35 | 32 | 35 | 0 |
| Frameless 7 + 35 | 32 | 34 | 0 |
| Recursive sum with a save on every recursive edge | 32 | 35 | 9 |

The cases above exercise the proposed layouts directly in assembly. Successful
execution does not imply that an arbitrary callee is safe without a compiler proof.

Before adoption, run both allocators and both emulator and RTL against the same
cases. Seed the older words with distinct canaries and check values, order, live
count, DSP, RSP, result, call count and memory effects. Include the following.

* Empty, one-word, 32-word and maximum certified prefixes. Force a one-word
  overflow and require an explicit safe path or compile-time rejection.
* Direct calls, CALLI, nested argument calls, recursion, mutual recursion,
  callbacks, multiple exits, tail calls, void results, hidden result pointers,
  16 and 17 argument words, variadics, aliasing and volatile memory.
* Invalid assembly reading one preserved position, mismatched ABI tags,
  changed direct targets, bad result arity and incompatible branch depths.
* Interrupt at maximum occupancy, switches with suspended calls and nested
  saves, fresh entry, failed bounds checks and terminal traps.
* Compare fixed-work clock counts with inlining disabled. Count frame accesses,
  save bytes, return-PC traffic and cache misses separately. Keep a checksum
  variant so eliminating the computation cannot look like a speedup.
