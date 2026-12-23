<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CPU and microcode

The ÆVUM 32 CPU is a 32-bit microprogrammed processor in the family of the MIT CADR Lisp machine. A small hardware core runs 64-bit microwords from a writable control store, and the microcode defines everything a programmer sees: the native instruction set, the stacks, traps and interrupt entry. The CPU is the only master on main RAM. It reaches memory and devices through the central service controller (CSC), which owns physical decode and the shared RAM cache. A memory management unit (MMU) gives each program its own address space, and programs run in user mode. The same design exists twice: as a C17 reference model that the simulator and desktop run, and as SystemVerilog RTL that runs on the MiSTer board.

![Block diagram of the CPU datapath: microsequencer, control store, microinstruction register, A and M banks, ALU, micro-return stack, dispatch table, native fetch queue, operand register file, bus interface and interrupt input](../diagrams/cpu-datapath.svg)

## Two layers: microcode and native code

Programs are written in native code: a stack-machine instruction set (native ISA v7) produced by the `aevumcc` compiler, the assembler and the Lisp system. The CPU hardware does not decode those instructions itself. Each native opcode indexes a dispatch table that names a microcode routine, and that routine performs the instruction one microword at a time.

| Layer | Unit of work | Defined by | Changed by |
|---|---|---|---|
| Microcode | One 64-bit microword per clock | [format v1](../../spec/microcode/format-v1.md) fields, [format v4](../../spec/microcode/format-v4.md) image | Loading a new `C32U` image |
| Native code | One 16-bit slot, or a 48-bit long form | [native ISA v7](../../spec/isa/native-v7.md), built on [v6](../../spec/isa/native-v6.md) | Rebuilding software with the matching image |

Because the instruction set lives in writable microcode, a new instruction is a microcode change plus a dispatch entry, not new hardware. See [Writable microcode defines the ISA](../decisions.md#principles) and [CADR-family writable-microcode CPU](../decisions.md#cadr-family-writable-microcode-cpu).

## Structure

The CPU keeps CADR's arrangement of two operand sources, A and M, feeding one ALU whose result goes to one destination. It drops CADR's paging hardware, delay slots and mirrored banks.

| Resource | Size | Notes |
|---|---|---|
| Control store | 4,096 × 64 bits | 12-bit micro-PC. Cold start fills it with HALT |
| Dispatch table | 1,024 entries of 12-bit targets | Value 4,096 marks an entry unset. Native opcodes use entries 0–255 |
| A scratchpad | 256 × 32 bits | L operand source and destination. The native image keeps its pointers here |
| M scratchpad | 16 × 32 bits | M0–M15, plus fixed M sources such as ZERO, NPC, IR and RSP |
| Micro-return stack | 32 entries | Used only by microcode CALL and RET. Separate from every guest stack |
| Operand register file | 64 × 32 bits | The native data stack. Private, with no RAM alias |
| Native fetch queue | 2 aligned words | Prefetches at NPC when the bus is idle |
| Flags | Z, N, C | Committed only by microwords with FLAGS set |
| Clock counter | 64 bits | Counts every running edge. On the board, `RDCTX 15` and `16` read the system timebase instead (see [Timing and clocks](#timing-and-clocks)) |

### The microinstruction register

The control store is read synchronously into the microinstruction register (MIR). The execute stage then reads A, M, the operand file and the dispatch table, computes the result, and presents the next micro-address to the control store on the same edge. One microword retires per clock, and there are no delay slots. A microword that needs the bus or a fetched instruction word stalls in the MIR and changes nothing until it retires. See [Horizontal microword and pipeline](../decisions.md#horizontal-microword-and-pipeline).

### The 64-bit microword

Every bit of a microword is defined, and a reserved value decodes as `Bad_Instruction`. The fields are summarised below. The [format v1 table](../../spec/microcode/format-v1.md) has every value and the decode rules.

| Bits | Field | Purpose |
|---|---|---|
| 63:60 | SEQ | NEXT, JUMP, CALL, RET, NATIVE, DISPATCH, HALT, TRAP, WAITIRQ |
| 59:57 | COND | Always, Z, NZ, N, NN, C or NC. Gates any SEQ except NEXT |
| 56:45 | TARGET | Jump or call address, TRAP reason, or DISPATCH base |
| 44:41 | ALU | PASS_L, PASS_M, ADD, SUB, AND, OR, XOR, NOT, shifts, MUL, EXTRACT, DEPOSIT, MULH, MULQ16 |
| 40:39 | L | A[A_ADDR], TOS, NOS, or DEEP (an operand at a named depth) |
| 38:31 | A_ADDR | A index, context selector, or operand depth |
| 30:26 | M | M0–M15 or a fixed source: ZERO, ONE, FOUR, TOS, NOS, NEXT_WORD, NPC, IR, DSP, RSP, RPOP, IE and fault registers |
| 25:24, 23:16 | DEST_KIND, DEST | One destination: an A word, an M register, or a machine register (TOS, NPC, DSP, RSP, RPUSH, IE, CTX, DEEP, XCHG…) |
| 15:14 | STACK | None, PUSH, POP or POP2 on the operand file |
| 13:11 | MEM | None, LOAD, STORE, LOADB or STOREB |
| 10 | FLAGS | Commit Z, N and C from the ALU result |
| 9:0 | POSITION, WIDTH − 1 | Bit field for EXTRACT, DEPOSIT and DISPATCH |

A microword applies its effects in a fixed order: read operands, compute, apply the stack operation, write the destination, perform the memory operation, then choose the next address. It may make at most one bus transaction of its own (a MEM operation, RPUSH or RPOP).

### Sequencing and dispatch

- **NEXT, JUMP, CALL, RET.** Ordinary sequencing. A false condition falls through to the next address. CALL and RET use the 32-entry micro-return stack, and overflow or underflow faults the CPU.
- **DISPATCH.** Extracts a field of up to 10 bits from the M operand, adds an unsigned base, and jumps through the dispatch table. An index above 1,023 or an unset entry faults visibly. Unlike CADR's OR indexing, the base need not be aligned. See [Dispatch and microcode images](../decisions.md#dispatch-and-microcode-images).
- **NATIVE.** Ends the current native instruction and admits the next one from the fetch queue (below).
- **TRAP n.** In the shipped image, `TRAP n` assembles as a jump to the trap delivery routine for reason *n*.
- **WAITIRQ.** Parks the CPU until an interrupt (below).
- **HALT.** Stops the CPU on its own address.

### Microcode images

Microcode ships as a fixed-size `C32U` image of 34,824 bytes: the magic `C32U`, version 4 as a 32-bit little-endian value, 4,096 little-endian control words and 1,024 little-endian 16-bit dispatch targets. Loaders reject a wrong header, length, invalid microword or out-of-range target before changing any state, and load both stores in one validated operation. The image is built from `microcode/native/stack-v6.uasm` by the microassembler; the historical file name is kept, but the output carries version 4. On the board, the MiSTer menu downloads the image into the CPU while it is held. A boot ROM that loads microcode from disk does not exist.

The protected profile uses a second image, `stack-v6-mmu.uasm`. It adds the MMU context selectors, RESUME and SYSCALL (see [Memory protection](#memory-protection-mmu)), and it is the image the default system runs. Load it only on a CPU with the MMU: the board's split CPU, or the C model with the protected profile selected.

## The native instruction set

![How one packed native instruction is fetched, checked for an interrupt, dispatched to its microcode handler and retired, including the FE long form and the trap and fault vectors 6 and 7](../diagrams/cpu-native-instruction.svg)

### Packed 8+8 encoding

Native code is a sequence of 16-bit slots at even byte addresses, two per aligned 32-bit fetch word. Each slot holds an opcode byte and an operand byte. For example, `ADD` is `05 00`, `LIT -1` is `01 FF`, and `LDL -4` is `32 00`. Operand meaning depends on the opcode: a signed literal, a PC-relative branch offset, a stack depth, or a frame offset.

When an operand does not fit in one byte, the long form uses the escape byte `FE`. The slot `FE op` is followed by a full 32-bit little-endian operand, six bytes in all, and may straddle a word boundary. `FF FF` is illegal in either slot, so an all-ones page traps. Packing replaced fixed 32-bit instruction words because three instructions (LDL, LIT, STL) had taken more than half of all clocks. See [Packed 8+8 instructions](../decisions.md#packed-88-instructions) and the [encoding table](../../spec/isa/native-v6.md#instructions).

### Fetch and admission

NPC holds the byte address of the next instruction. Whenever the bus is otherwise idle, the fetch unit reads aligned words at NPC into a two-word queue. A word that arrives on one edge is usable from the next. Any committed store that overlaps a queued word flushes the queue, so self-modifying code and code loaders work without extra instructions. See [Native prefetch and hardware dispatch](../decisions.md#native-prefetch-and-hardware-dispatch) and [native fetch v6](../../spec/microarchitecture/native-fetch-v6.md).

When a microword with SEQ NATIVE retires, the CPU tries to admit the next instruction, in this order:

1. Wait until the head word is queued. An odd NPC fails at once as a memory error.
2. If IE and the sampled IRQ are both set, clear IE and enter vector 6. Nothing of the pending instruction is consumed.
3. Decode the slot. A poisoned head word is a memory error. An illegal header enters vector 5 (trap reason 8).
4. For an `FE` long form, wait for the second word as well. The interrupt test of step 2 repeats on every waiting edge.
5. Look up the canonical opcode in the dispatch table.
6. Admit: set IR, IR_ADDRESS, the instruction length and the decoded operand latch together, advance NPC by 2 or 6, count the dispatch and load the handler's first microword into the MIR.

The handler reads its decoded operand through the M source `NEXT_WORD`, with no further fetch. Its last microword carries NATIVE, so the next admission overlaps the end of the current instruction. A simple instruction such as `ADD` is one microword: `ADD NOS TOS -> TOS POP NATIVE`. An instruction either completes or never starts, because interrupts are tested only at admission.

### Operand register file

The data stack is a private file of 64 registers inside the CPU, with no RAM alias. PUSH and POP move the live count; position zero is the top of stack (TOS). Register operations never touch memory. Software saves and restores the file explicitly:

| Opcode | Name | Effect |
|---|---|---|
| `3B` | SAVE | Store every live operand and the count below DSP, then empty the file |
| `50` | RESTORE | Reload one saved frame, keeping at most one live result above it |
| `51` | EI_RET | Pop a return address from RSP and enable interrupts, with no interrupt frame |

DSP is a software-managed pointer used only by SAVE and RESTORE. The compiler brackets calls with SAVE and RESTORE when values must survive, as the [v7 calling convention](../../spec/abi/c-calling-v7.md) describes. A full file needs 260 bytes of stack. Checks for underflow (vector 1) and overflow (vector 2) happen before anything is written. See [Private operand register file](../decisions.md#private-operand-register-file-owner) and [format v4](../../spec/microcode/format-v4.md#explicit-frames).

### Return stack and calls

The return stack is in RAM, addressed by RSP and bounded by RS_LIMIT and RS_BASE. `CALL` pushes the address of the next instruction through RSP; `RET` pops it. Overflow and underflow enter vectors 4 and 3. Each push or pop is an ordinary bus transaction.

### Stack exchange

`PICK n` (`2D`) copies the operand at depth *n* to a new top, `XCH n` (`49`) swaps the top with depth *n*, and `PUT n` (`4A`) stores the top over depth *n* and pops. Each takes one clock at any depth up to 63, because the microword names the depth through `A_ADDR 255` and the operand file reads it directly. `PICK 0` is DUP, `XCH 1` is SWAP and `PUT 0` is DROP. This lets a one-pass compiler keep locals on the stack. See [Stack exchange](../decisions.md#stack-exchange).

### Block and rectangle operations

Bulk moves are single instructions that run as microcode loops:

| Opcodes | Names | Work |
|---|---|---|
| `3E`–`42` | MOVEW, MOVEB, FILLW, FILLB, OUTW | Move or fill words or bytes, or stream words to one device port |
| `46`–`48` | MOVER, FILLR, MOVEK | Copy, fill or key-copy a 2D rectangle described by an 8-word RAM descriptor |

Each works in chunks of 32 units. When work remains after a chunk, the microcode writes progress back to the operands and points NPC at the same instruction, so an interrupt can be taken between chunks and the instruction resumes where it stopped. A range check failure traps with reason 15, or returns the outstanding count when the caller asked for a soft refusal. See [Microcoded block operations](../decisions.md#microcoded-block-operations) and [native v5.1](../../spec/isa/native-v5.1.md).

### Lisp assists

`STACKROOM` (`4B`) checks the reserves below both DSP and RSP in one instruction. `LIVEPAIR` (`4C`) tests whether a pair pointer is live against the Lisp world's bitmap. `PAIRSET` (`3D`) installs the pair heap. These remove per-call checks that dominated Lisp time. See [Lisp assists](../decisions.md#lisp-assists).

### Other instructions

`WAITIRQ` (`45`) parks the CPU (below). `NOP` is `43`. `MULH`, `MULQ16` and `MULW` (`4D`–`4F`) give the high word, the Q16.16 product and both words of a signed 32×32 multiply. `RDCTX` and `WRCTX` read and write context registers by selector. `SETTVEC` (`3C`) installs the trap handler. `SYSCALL` (`52`) exists only in the protected image: in user mode it leaves through the trap path with reason 16. Opcode `44` and `50`–`FD` are free for custom instructions through the writable dispatch table, except where v7 or the protected image assigns them.

## Interrupts, traps and faults

### Vectors

Micro-addresses 0–7 are fixed entry points. Entering a vector saves no state; the microcode at the vector decides what to do.

| Vector | Cause | Shipped microcode |
|---|---|---|
| 0 | Reset | Read RAM size, lay out memory, start native code |
| 1, 2 | Operand file underflow, overflow | Trap reasons 1, 2 |
| 3, 4 | Return stack underflow, overflow | Trap reasons 3, 4 |
| 5 | Illegal instruction header | Trap reason 8 |
| 6 | Interrupt at an admission boundary in supervisor mode | Push NPC on the return stack, SAVE the operands and jump to the handler. Trap reason 10 if none is set |
| 7 | Memory error while `FAULT_VECTOR` is set, or any user exit | Trap reason 12, or 14 for a strict device refusal. In user mode, a user exit (below) |

### Interrupts

The CPU has one interrupt request (IRQ) input, the OR of the interrupt controller's enabled pending sources, and one interrupt-enable bit (IE). The CPU samples IRQ only at a native admission boundary. If IE and IRQ are both set, it clears IE and enters vector 6 instead of admitting the instruction at NPC. The microcode pushes that NPC on the return stack, performs SAVE, and jumps to the kernel handler. `IRET` requires an empty file, performs RESTORE, returns and sets IE. Polling in microcode would have cost about 10% on tight loops. See [Interrupts at native instruction boundaries](../decisions.md#interrupts-at-native-instruction-boundaries).

In user mode an interrupt is a user exit instead. The CPU leaves user mode through vector 7 with MMU status `97` and trap reason 12, and the frame records the pending instruction. The kernel serves the interrupt and returns with RESUME.

A device event raised on edge *e* is first visible to the CPU on edge *e* + 1, in the C model and the RTL alike.

### WAITIRQ

`WAITIRQ` is one microword. With IE set, the CPU parks in phase 7 and devices keep running. The first edge with IRQ high clears IE and enters vector 6 with NPC on the following instruction. With IE clear it does nothing. The kernel's idle task uses it, and the C runner skips quiet clocks while parked. See [WAITIRQ](../decisions.md#waitirq) and [interrupt wait](../../spec/microarchitecture/interrupt-wait.md).

### Traps and faults

Native traps carry a reason number. The microcode writes a trap frame and enters the handler installed by `SETTVEC` on its own trap stack. With no handler, or while a trap is already being delivered (a double fault), the CPU halts with `Micro_Trap`. A trap in supervisor mode is not resumable: the failed continuation's operands are discarded. A trap in user mode is a user exit and is always resumable (see [Memory protection](#memory-protection-mmu)). See [Catchable faults](../decisions.md#catchable-faults) and [native v3](../../spec/isa/native-v3.md#trap-delivery).

| Reasons | Meaning |
|---|---|
| 1–4 | Operand or return stack underflow or overflow |
| 5–7 | Lisp: pair heap exhausted, invalid pair, invalid fixnum |
| 8 | Illegal instruction header |
| 9 | Divide by zero |
| 10 | Interrupt with no handler |
| 11 | Invalid context selector, a disarmed user entry, or SYSCALL in supervisor mode |
| 12 | Bus error (vector 7) |
| 13 | Invalid pair descriptor |
| 14 | Strict device refusal |
| 15 | Block operation range refusal |
| 16 | System call (SYSCALL in user mode) |

Microcode-level faults (`Bad_Instruction`, `PC_Overflow`, `Dispatch_Overflow`, `Dispatch_Missing`, micro-return overflow and underflow, `Memory_Error`, `Micro_Trap`) stop the CPU in phase `Faulted`. They indicate broken microcode, not a guest error, except `Memory_Error`, which reaches vector 7 when `SETTVEC` has set `FAULT_VECTOR`. Vector 7 latches the failing address (`FAULT_ADDRESS`) and the instruction's address (`FAULT_PC`).

## Timing and clocks

| Clock | Rate | Applies to |
|---|---|---|
| Reference timing | 16 MHz | The C17 model: one microword per clock, RAM access 3 edges, device access 2, ROM 4 |
| Board CPU and CSC | 32 MHz | One 31.25 ns period, shared by the CPU, MMU and CSC on one PLL output |
| Board graphics and synthesizer | 64 MHz | Separate domains behind the CSC |
| Board SDRAM controller | 96 MHz | Behind the CSC's registered reply |

The C model counts edges exactly and is the timing contract for software. It does not reproduce the board's cache and SDRAM cycle counts.

Guest time is 16 MHz on both. On the board the system device keeps one 64-bit timebase that advances on every second CPU clock while the guest runs, and both timers step with it. `RDCTX 15` and `16` read the timebase, not a CPU clock count, so it keeps counting while DMA snoops or stalls hold the CPU. It stops while the guest is in reset, parked, halted or faulted. It measures time, not CPU work. See [mister-compact-v2](../../spec/devices/mister-compact-v2.md#identification-and-memory). See [Clock and approved CPU upgrades](../decisions.md#clock-and-approved-cpu-upgrades-owner) and [memory v9](../../spec/bus/memory-v9.md).

## Two implementations

### The C17 reference model

`hardware/cpu/` holds the reference model. Each call advances one clock edge with explicit fixed-width state, and hosts reach it only through the versioned C ABI. It implements the sequencer, the fetch queue and admission, the operand file, the bus unit, faults, and CPU snapshots. Loading a version 4 image selects the private operand file.

The model also implements the protected profile of the split CPU: privilege, both TLBs, the page walker and the user trap record ([protected profile v1](../../spec/microarchitecture/protected-profile-v1.md)). `aevum_cpu_configure_mmu` in [C ABI v23](../../spec/abi/c-odin-v23.md) selects it for a RAM size. The emulator selects it, with the `stack-v6-mmu` image, when the native image ends with the tag `CONS32:MMU:USER1`, as the default kernel does. Guests see the same results and trap records as on the RTL. Clock counts differ, because the model is the sequential microcoded CPU and not the split pipeline. A snapshot of a protected machine uses [format v22](../../spec/snapshots/format-v22.md).

### The board CPU

On the MiSTer board the CPU is `aevum_cpu` in `fpga/processor/compact/`, built with the split profile (`AEVUM_SPLIT_NATIVE`, passed by `build.ps1 -CompactV2 -SplitNative`). It executes the same microcode, with these additions behind the same architectural behaviour:

- **Instruction cache.** 2 KiB, 64 sets, two ways, 16-byte lines. Fetch reads the predicted word and its successor together, so a long instruction can cross a line.
- **Data cache.** 2 KiB write-back, 512 direct-mapped words, kept coherent with the CSC and the list engines by probes.
- **Native execution pipe.** `aevum_native_pipe` and `aevum_split_exec` run common handlers (LIT, DUP, arithmetic, comparisons, shifts, products, divides, NOT, JZ) as decoded operations with four ordered result slots, and retire them in order. Other instructions, including CALL, RET, SAVE, RESTORE, MULW and device access, run on the ordinary sequencer.
- **Branch predictor.** `aevum_predict` predicts JZ with 256 two-bit counters and RET and EI_RET with an eight-entry return stack. JMP and CALL follow their decoded target. JMPI and CALLI are predicted to fall through. Every prediction is checked against the real target, and a wrong one discards the fetched words.
- **Radix-4 divider.** `aevum_radix4` serves DIV, MOD, DIVU and MODU, two quotient bits per clock. Independent divides issue every 19 clocks in the [unit simulation](../../fpga/processor/split/results.md#arithmetic). A zero divisor takes the normal microcode trap.
- **MMU.** Two TLBs and a page walker (below).
- **Timebase input.** `RDCTX 15` and `16` read the system device's 64-bit timebase over a 64-bit TIME link from the system slot.

Control-store and dispatch writes are accepted only during reset or while the CPU is halted or faulted, and each control word is checked for a valid encoding first. The CPU sees CSC replies through a registered port, so no live device reply enters execution. See [The CSC serves the bus](../decisions.md#the-csc-serves-the-bus-owner) and [csc-io](../../fpga/mister/csc-io.md).

## Memory protection (MMU)

The memory management unit (MMU) is part of the board's split CPU and of the C model's protected profile. The `stack-v6-mmu` microcode arms it, and the default system runs that image. The kernel runs in supervisor mode with physical addresses. Programs run in user mode, each in a 4 GiB virtual address space of its own, so the CSC caches and the list engines still see only physical addresses. See [Memory protection](../decisions.md#memory-protection) and [the MMU contract](../../fpga/processor/split/mmu.md).

| Feature | Behaviour |
|---|---|
| Translation lookaside buffers (TLBs) | Two, one for instructions and one for data, each 16 direct-mapped entries. Only user lookups use them |
| Page tables | Two levels, 10 + 10 index bits, 4 KiB pages, entries in pinned main RAM |
| Leaf permissions | X, W, U and V bits. W and X together are invalid |
| Walker | A third owner on the CPU bus, one word read per level |
| Guards | User page zero always faults. User accesses never reach ROM or devices |
| Faults | Enter microcode vector 7 with a status code: miss, absent, permission, frame range, bus error, privilege or software trap, interrupt |
| Retention | Translations survive ENTER and every user exit. Only reset, a ROOT write, FLUSH and clearing ENABLE invalidate them |

Software controls it with `RDCTX` and `WRCTX` selectors 24–30: ROOT (page directory base), ENTER (jump to a virtual user PC), the last user exception status, fault address, fault PC and NPC, CTRL (bit 0 ENABLE, bit 1 FLUSH both TLBs) and RESUME. Context access, HALT, interrupt control, `SETTVEC`, `PAIRSET` and `WAITIRQ` are privileged in user mode.

### User exits and restart

Every trap taken in user mode is a user exit: a fault, a privileged or illegal instruction, an interrupt, a stack trap or SYSCALL. The CPU leaves user mode, latches the MMU status, fault address, PC and NPC, and writes a 340-byte trap frame that holds the user's live operands and IE. `WRCTX 30` (RESUME) reloads a frame and enters user mode at its PC word. The kernel uses this to retry a faulting instruction once it has repaired the mapping, to continue after an instruction it emulated, or to start a handler ([ADR 0069](../../archive/adr/0069-resumable-protected-entry.md)).

Every user instruction can be retried at its PC after a fault. SAVE and RESTORE touch both ends of their frame before any operand moves, and block and rectangle operations record exact progress before the fault is delivered. In user mode the microcode's RAM-end checks compare with 4 GiB, so only the page tables limit a user address ([ADR 0073](../../archive/adr/0073-user-mode-default-and-restartable-instructions.md), [native v6](../../spec/isa/native-v6.md#optional-protected-cpu-profile)). The kernel builds on this to map stack pages on first touch and to emulate device accesses for programs that hold a device claim.

## Limits

- 4,096 microwords, 1,024 dispatch entries, 32 micro-return entries and 64 operand registers.
- No floating point. Divide is a microcode loop on the reference model and a separate unit in the split pipe.
- An interrupt waits for the current instruction or block chunk to finish.
- No instruction-set compatibility is kept between versions: microcode, kernel and software are rebuilt together. See the [principles](../decisions.md#principles).

## Planned

Approved by the owner on 17 December 2026 and not built. It is not part of the hardware contract yet.

- **Five-stage pipeline.** A deeper native pipeline than the current execution pipe, which leaves CALL, RET, memory and device access on the sequencer. The branch predictor and radix-4 divider approved on the same day are built (see [The board CPU](#the-board-cpu)).

The hardware specification freezes once the SDRAM work is complete.

## Where it lives

| What | Path |
|---|---|
| Microword format and image | [spec/microcode/format-v1.md](../../spec/microcode/format-v1.md), [spec/microcode/format-v4.md](../../spec/microcode/format-v4.md) |
| Sequencer, vectors and faults | [spec/microarchitecture/processor-v1.md](../../spec/microarchitecture/processor-v1.md) |
| Protected profile | [spec/microarchitecture/protected-profile-v1.md](../../spec/microarchitecture/protected-profile-v1.md), [fpga/processor/split/mmu.md](../../fpga/processor/split/mmu.md) |
| Fetch and admission | [spec/microarchitecture/native-fetch-v6.md](../../spec/microarchitecture/native-fetch-v6.md), [spec/microarchitecture/interrupt-wait.md](../../spec/microarchitecture/interrupt-wait.md) |
| Native ISA | [spec/isa/native-v7.md](../../spec/isa/native-v7.md), [spec/isa/native-v6.md](../../spec/isa/native-v6.md) |
| Calling convention | [spec/abi/c-calling-v7.md](../../spec/abi/c-calling-v7.md) |
| C17 model | [hardware/cpu/](../../hardware/cpu/) (the MMU in `mmu.c`, `mmu_walk.c`, `mmu_fetch.c`), constants in [hardware/include/aevum.h](../../hardware/include/aevum.h) |
| Native microcode | [microcode/native/](../../microcode/native/) (`stack-v6.uasm`, `stack-v6-mmu.uasm`) |
| Microassembler and image tools | [toolchain/microassembler/](../../toolchain/microassembler/), [microcode/](../../microcode/) |
| Board CPU RTL | [fpga/processor/compact/](../../fpga/processor/compact/) (`aevum_cpu.sv`, `aevum_mmu.sv`, `aevum_operand_file.sv`) |
| Split execution and prototypes | [fpga/processor/split/](../../fpga/processor/split/) |
| Board CPU/CSC port | [fpga/mister/csc-io.md](../../fpga/mister/csc-io.md), [fpga/processor/compact/aevum_csc_cpu.sv](../../fpga/processor/compact/aevum_csc_cpu.sv) |
| C model tests | [tests/components/](../../tests/components/) (`cpu_*_test.c`) |
| Model tests of the protected profile | `make test-mmu-model` and `make test-mmu-kernel-model` |
| RTL tests | [fpga/test/compact/private.sh](../../fpga/test/compact/private.sh), [fpga/test/compact/test.sh](../../fpga/test/compact/test.sh) (`--mmu`, `--fixed`), [fpga/test/compact/mmu_test.sv](../../fpga/test/compact/mmu_test.sv), [mmu_retain_test.sv](../../fpga/test/compact/mmu_retain_test.sv), [timebase.c](../../fpga/test/compact/timebase.c) |
