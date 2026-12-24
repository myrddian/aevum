<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Decisions

This page lists the design decisions that hold today, each with its reason. It replaces the architecture decision records (ADRs), which are kept as history in [archive/adr](../archive/adr). Where the code or a specification disagrees with this page, the specification wins and this page is out of date.

The page was condensed on 18 December 2026 from ADRs 0001–0068 and the owner's later rulings. Each ADR was checked against the code at that date. The [ADR index](#adr-index) at the end shows where each old ADR went, so a code comment that cites "ADR 0024" can be followed here. On 22 December 2026 it took in ADRs 0067 (LIBKIT) and 0069–0077, checked against the code and specifications of that date. Two numbers name two ADRs each, 0067 and 0069; the index lists both by file name.

Entries marked **proposed** describe code that is built and tested but whose ADR still awaits the owner's acceptance.

## Changing a decision

- Edit the entry here in the same change that alters the behaviour, and update the specification it points to.
- Say in the entry what replaced the old choice and why. The archive keeps the earlier reasoning.
- Mark a decision as **owner** when the project owner made it. Other entries are rulings made while writing the design, and the owner may overturn them.

## Principles

These run through many decisions.

- **One deterministic clock model.** The C17 model owns every clock transition. Hosts change hardware state only through the versioned C ABI, between edges.
- **The hardware contract is the truth.** The MiSTer RTL defines what guests see as V2. The emulator follows it, and throughput claims need RTL or board measurements.
- **Measure, then decide.** Changes cite benchmark figures. Timing is measurement and never a pass/fail test.
- **No compatibility while the machine is being built** (owner). New ISA, image, snapshot and disk versions replace old ones, and software is rebuilt as a set.
- **Software checks, hardware stays small.** Software admits command lists, copy descriptors and pixel programs, and the hardware trusts them.
- **Hints never change results.** Dropping every hint, such as a TRAM LOAD, leaves the output identical.
- **Backpressure stays local.** A stalled device withholds READY only for its own accesses. No device pauses another.
- **No implicit or speculative side effects.** No hidden spills, no speculative stores, MMIO or list operations.
- **Refusals are visible and recoverable.** Unsupported features return UNAVAILABLE or a signed status, and software probes capability bits before use.
- **The kernel provides mechanism and programs own policy.** Protocols, redraws and GUI composition live in programs.
- **Default fast, mark the exceptions** (owner). For example, the compiler reuses values unless an object is tagged.
- **Agent parity.** Whatever a person can do at the console or in the debugger, MCP can do too, through documented records.
- **Writable microcode defines the ISA.** A hardwired instruction set is ruled out.
- **One source tree runs on host and machine.** The compiler, `ld` and `make` are written in the compiler's own subset behind `sys.h`.
- **Keep things small.** Files and routines stay within the size limits, and replies, snapshots and budgets are bounded.

## CPU and microcode

### CADR-family writable-microcode CPU
The CPU is a writable-microcode machine in the CADR family: a 32-bit datapath, separate A and M banks, one destination per microword, no branch delay slots, and a micro-return stack kept apart from the guest stacks. It reaches memory through a synchronous, byte-addressed bus. Copying CADR's netlist would have brought its paging, timing and mirrored banks along, and a fixed ISA would take the instruction set out of writable microcode. See [processor-v1](../spec/microarchitecture/processor-v1.md).

### Horizontal microword and pipeline
The control store holds 4,096 64-bit microwords, read synchronously into the MIR, and one microword retires per clock with no delay slot. The A scratchpad has 256 words, dispatch has 1,024 entries and the micro-return stack has 32. Vectors 0–7 are micro-addresses. The earlier 48-bit, three-edge prototype needed about 100 clocks per native ADD. See [format-v4](../spec/microcode/format-v4.md).

### Dispatch and microcode images
Dispatch adds an unsigned base to a field, then checks the index against the 1,024-entry table. An unset entry faults visibly. Control and dispatch stores ship together in one fixed-size, versioned, little-endian image (`C32U`), loaded in one validated operation. CADR-style OR indexing would force bases to be aligned to field widths. Microcode is loaded by the host, the monitor or, on MiSTer, the HPS download. Loading microcode bands from disk through a boot ROM was proposed but never built.

### Native prefetch and hardware dispatch
A two-word native instruction queue fetches at NPC whenever the bus is idle, and a NATIVE microword dispatches on the opcode. A store that hits a queued word flushes the queue. Fetching and dispatching in microcode had dominated native instruction cost. See [native-fetch-v6](../spec/microarchitecture/native-fetch-v6.md).

### Interrupts at native instruction boundaries
The CPU has one IRQ input and an IE bit. An interrupt is taken only at a NATIVE dispatch boundary, by entering vector 6, which clears IE. Every native instruction therefore either completes or never starts. Polling in microcode would cost about 10% on tight loops.

### Catchable faults
When `FAULT_VECTOR` is set, a native-mode Memory_Error enters vector 7 and latches the fault address. `SETTVEC` installs a trap handler and frame, so traps reach the kernel on a separate trap stack. A supervisor trap cannot be resumed, and a double fault halts the CPU. An exit from user mode can be resumed: see [Resumable user exits and system calls](#resumable-user-exits-and-system-calls). A bad pointer or `1/0` must not take down every task.

### WAITIRQ
`WAITIRQ` parks the CPU until an interrupt arrives, while devices and clocks keep advancing. With interrupts masked it does nothing. The kernel's idle task uses it, and the C runner may skip quiet clocks. See [interrupt-wait](../spec/microarchitecture/interrupt-wait.md).

### Microcoded block operations
`MOVEW`, `MOVEB`, `FILLW`, `FILLB` and `OUTW` move or fill memory in bounded chunks of 32 units, so interrupts are taken between chunks. Each operation and direction has its own microcode loop. RAM-only ranges skip the refusal checks, and progress is written back once per chunk. A flagged refusal returns the count still outstanding, and a strict refusal traps. `MOVER`, `FILLR` and `MOVEK` copy, fill or key-copy a 2D rectangle described by an 8-word RAM descriptor. Graphics, sound, libc, Lisp and the GUI all need predictable bulk transfers, and MOVEW had cost about 26 clocks per word against 6 for the bus itself.

### Clock and approved CPU upgrades (owner)
On the MiSTer board the CPU and the CSC run at 32 MHz from one PLL output, and graphics and synthesis run at 64 MHz. The reference emulator keeps 16 MHz timing, and guest time stays in 16 MHz edges on both (see [One machine timebase](#one-machine-timebase)). Approved on 17 December 2026: a branch predictor, a radix-4 divider, a five-stage pipeline and the MMU. The branch predictor, the divider and the MMU are built and in the board's split CPU. The five-stage pipeline is not built: a shorter execution pipe runs the common native instructions, and the rest run on microcode. The hardware specification freezes once the SDRAM problem is solved.

### One machine timebase
The system device owns one 64-bit timebase. On the board it advances every second CPU clock while the guest runs, so it counts 16 MHz edges as the emulator does. Both timers step with it, and `RDCTX 15` and `16` read it. CPU holds, DMA snoops and the CPU clock rate do not affect it. It stops in reset, while the supervisor parks the CPU, and when the CPU halts or faults. `TimeEdges` therefore measures elapsed time, not CPU work: one edge is two CPU clocks on the board. The CPU's own counter had run at 32 MHz and lost counts to every snoop, so a sleep lasted twice as long and Robomaze's music fell out of time from build 67. The timebase runs on the CPU clock, because every board clock comes from one PLL and a separate domain would add crossing logic without accuracy. See [mister-compact-v2](../spec/devices/mister-compact-v2.md).

### Memory protection
The MMU checks user accesses before they issue: a 16-entry code TLB and a 16-entry data TLB over two-level 4 KiB page tables, armed by the `stack-v6-mmu` microcode. Supervisor addresses are physical. CSC cache and list addresses stay physical too, so protection never slows physical bus service. Translations survive ENTER and every user exit. Only reset, a ROOT write, a FLUSH and a CTRL write that clears ENABLE invalidate them, and only a ROOT change clears the branch predictor. A system call or interrupt therefore returns to warm TLBs, while a process switch writes ROOT and flushes. Address-space identifiers wait for a refill measurement. The board RTL and the C model's protected profile implement the MMU, and the default kernel runs programs under it. This replaces the original single privileged flat address space. See [protected-profile-v1](../spec/microarchitecture/protected-profile-v1.md) and [the split CPU's MMU notes](../fpga/processor/split/mmu.md).

### Resumable user exits and system calls
When vector 7 is taken from user mode, the trap frame, which is kernel memory, keeps the live operand count and all 64 operand words beside PC, NPC, the stacks, the bounds, IE and the fault address. The privileged RESUME (`WRCTX 30`) restores them and enters user mode at the frame's PC word. The kernel leaves that word alone to retry, copies NPC into it to continue after emulating the instruction, or points it at a handler. `SYSCALL` (opcode `52` in the MMU image) delivers reason 16 with PC at the next instruction, and traps with reason 11 in supervisor mode. Each thread's frame grows by 260 bytes. Before this, every user exit discarded the operand file, so a system call could not return a result, a timer could not preempt a user task and the kernel could not emulate an access. See [native-v6](../spec/isa/native-v6.md#optional-protected-cpu-profile).

### Every user instruction is restartable (proposed)
After any fault in user mode the kernel can repair the cause and RESUME at PC, and the program reaches the state of an uninterrupted run. Progress lives only in architectural state. SAVE stores its count word first and its highest word second, so both pages are proven before any operand pops. RESTORE loads its highest word before it pops. A fault inside a MOVEW or MOVEB loop commits exact progress for the units already done. A rectangle operation whose descriptor crosses a page first writes two descriptor words back, which proves both pages writable. Fills and OUTW replay their chunk, which stores the same values. In user mode the microcode's address checks compare against 4 GiB instead of installed RAM, so only the page tables limit a user address. Supervisor tasks keep the RAM checks. Without restart the kernel could not page, because lazy allocation, stack growth and copy-on-write can fault inside SAVE or a block move. The change is microcode only, and the emulator and C model run the same image. See [format-v4](../spec/microcode/format-v4.md).

## Instruction set

### A stack machine defined in microcode
The native ISA is a 32-bit stack machine with separate data and return stacks. The native microprogram fetches and dispatches opcodes, and calls use the guest return stack in RAM. `TRAP` carries a reason byte. Native semantics live in writable microcode, not in the C core. See [native-v7](../spec/isa/native-v7.md).

### Packed 8+8 instructions
Instructions are 16-bit slots addressed by byte PC: an opcode byte and a compact operand byte, two slots per fetch word. One `FE` escape carries a full 32-bit operand, and `FF FF` is illegal. An instruction is admitted atomically across its slots, so interrupts and faults see one boundary. LDL, LIT and STL had taken 56.6% of clocks, and packing cut 17–36% of clocks across the measured workloads.

### Private operand register file (owner)
The data stack is a private 64-entry operand register file with no RAM alias and no implicit transfers. Software saves and restores it explicitly, the compiler through the v7 calling convention and the kernel in full on interrupt entry. `DSP` is a pointer managed by software, and the return stack stays in RAM. Implicit eviction cost a lot and could start memory traffic in the middle of a register operation. See [c-calling-v7](../spec/abi/c-calling-v7.md).

### Stack exchange
`PICK n`, `XCH n` and `PUT n` reach depth *n* of the operand file in one clock, and underflow and overflow are checked before anything is written. Cheap deep access lets a simple one-pass compiler keep locals on the stack, as x87 `FXCH` does. LDL and STL had taken 21–39% of clocks.

### Lisp assists
`STACKROOM` checks both native stack reserves in one instruction, and `LIVEPAIR` tests whether a pair is live against the world bitmap. The allocator and the collector keep their own barriers. Per-entry reserve checks and per-cons validation had taken most of the editor's Lisp time.

## Memory and bus

### Memory map and wait states
RAM starts at 0 and runs to `RAM_SIZE − 1`, with one wait clock. A 128 KiB read-only ROM sits at `FFFE0000` with two wait clocks. Devices sit just below the ROM in the I/O range, and unmapped addresses return ERROR. These wait clocks are the C model's timing contract. The board is not clock-exact with it, because the CSC's RAM cache makes latency vary. See [memory-v9](../spec/bus/memory-v9.md).

### RAM size is reported
`RAM_SIZE` at `F005D000` reports board RAM: a whole number of MiB from 16 to 256. The emulator defaults to 16 MiB, and the compact MiSTer board has 32 MiB. The power-on layout is derived from it, because the emulator configuration and the board can differ.

### Fixed ends, one page pool
The null page, the info block (`00001000`) and the kernel shims (`00002000`) are fixed at the bottom of RAM. The kernel, its 1 MiB system heap and 64 + 64 stack slots sit at the top. Everything in between, from `00004000`, is one pool of 4 KiB pages, with code taken from the low end and heaps from the high end. Placed memory cannot move, so allocating from both ends is the main defence against fragmentation.

### Two memory pools (owner)
The CPU owns the SDRAM pool: main RAM and sample RAM. Graphics owns the DDR3 VRAM pool. The CPU cannot address VRAM: data reaches it through an upload FIFO window, and the CPU stays the only master on its own pool. Pixels the CPU draws become uploads, and VRAM-to-VRAM work uses the command processor. This keeps CPU timing deterministic while graphics gets burst access to large DDR3. See [mister-compact-v2](../spec/devices/mister-compact-v2.md).

### CPU priority and list engines
The CPU has bus priority. List (DMA) engines take one beat at a time when the CPU leaves a slot free, and a device cannot tell a list write from a CPU write. On MiSTer the CSC runs two independently started lists that share IRQ 8. Each list executes END, MOVE, COPY, SIGNAL, LOOP and JUMP, with no timed WAIT and no PCM ingress. The kernel owns both lists (see [Sequencer jobs on the compact banks](#sequencer-jobs-on-the-compact-banks-proposed)). Between 14 and 17% of bus clocks had been idle, and the same lists must run on the C model and the FPGA with very little logic.

### Sequencer jobs on the compact banks (proposed)
The kernel runs its sequencer jobs (`SeqOpen` and the rest) on the two compact DMA banks and supplies in software what the banks lack. GENERATION is a kernel counter per bank, and the job keeps its authority and its DATA and SCRATCH bounds. `SeqOpen` admits every pair once, before the first START: the opcode, the loop and jump targets, a final END, each MOVE target and each COPY endpoint against its authority's list (sound voices and the sample port, or the graphics Copper banks, frame slots, frame list, upload window and PP job registers), and every RAM extent inside the job's DATA. With no pending register for IRQ 8, the handler reads the EVENTS of each bank that holds a job. At most two jobs run at once, and system copies and sample batches stay on the full machine. The owner ruled on 20 December 2026 that no program programs a bank itself, privileged or not, because a list can write any physical address. Admission costs one pass at open, not one per transfer, and a passed job runs at the engine's full speed. See [kernel-v17](../spec/abi/kernel-v17.md#sequencer-jobs). The DMA section of [mister-compact-v2](../spec/devices/mister-compact-v2.md#dma) has not caught up: it still says the jobs are unavailable.

### Software admits COPY
Software checks each COPY descriptor's alignment, extent, direction and authority before a list starts. The FPGA moves aligned words only, and only a completed write advances progress. Byte tails and odd lengths stay on the CPU. The hardware then needs only a counter, two addresses and one data word.

### The CSC serves the bus (owner)
The central service controller owns physical decode, the shared RAM cache, both list engines and four peripheral slots. CPU requests get a registered reply, so execution never sees a live device reply. Stores, MMIO and list operations are never speculative. Build 67 showed that splitting execution from I/O closes timing. See [csc-io](../fpga/mister/csc-io.md).

### Local backpressure
Machine reset belongs to the machine, and video's "initialised" signal only releases a one-time boot hold. A stalled device withholds READY for its own accesses only. There is no global video pause, so other devices keep running. Isolation is checked at elaboration and again after fit. Using a video signal as a reset or CPU hold had let graphics stall audio, I/O and memory.

### SDRAM controller
Memory takes one ordered request slot with a registered reply. The PCM port moves one word per accept and never speculates. The main-RAM cache lives in the CSC. ROM, PCM and MMIO are never cached. The controller is PSX-derived and runs at 96 MHz with a phase-shifted pin clock and two-beat reads, and it trains its first-beat capture on cold start. This replaced the fixed-wait and two-column controllers, which returned shifted or duplicated halfwords (builds 44 and 85d). No ADR recorded the change. PCM readback tests use distinct halfwords so that a duplicated beat fails.

## Devices

### Memory-mapped devices as a byte array
Peripherals live in one I/O range, `F004B000`–`F005FFFF`, just below the ROM, and registers with side effects are full words. The C model holds all device state as an explicitly laid-out little-endian byte array, independent of SDL and the transports. This keeps clocked endpoints independent of the host and gives snapshots a layout that works across hosts. See [mmio-v15](../spec/devices/mmio-v15.md) and [mmio-v14](../spec/devices/mmio-v14.md).

### Interrupt controller
`PENDING`, `ENABLE` and `ACK` registers feed the CPU's single IRQ input, which is raised when any enabled source is pending. Sources include the timers, input, disk (3), mailbox, sound (5), blank (6), DMA (8) and frame start and publish (9, 10). Graphics LOST also raises source 10. The owner has assigned source 11 to the data link of the I/O adapter, which widens the registers to 12 bits when the link is built.

### Timers and mailboxes
Two timers, which can be polled or raise interrupts, remain from the first device set. Timer 0 is the 10 ms scheduling tick, and Timer 1 serves kernel deadlines. Both count 16 MHz edges, on the board from the [machine timebase](#one-machine-timebase). The one-word mailboxes exist only in the compatibility profiles: V2 answers ERROR for their page and ties IRQ 4 low.

### Startup text console
The startup console is an 80 × 30 window of 8 × 16 CP437 cells, drawn by hardware rather than the CPU. On V2 it is white on black: attributes can only be read back, there is no text over graphics, and the font ROM is private. Programs that draw a raster use a software font. Drawing glyphs in software had cost about 2.4 million clocks per scroll.

## Graphics

### V2 is the only graphics hardware (owner)
The MiSTer compact RTL contract is what guests see as V2, and hosts default to `--graphics v2`. Graphics version 2 reports `SYSTEM_FEATURES` 24 (bit 3 for V2, bit 4 for the I/O adapter) and STATUS bit 10. VRAM is 16 MiB, and main RAM is 32 MiB on the board. Input TRAM is 64 KiB, map RAM 16 KiB, and there are two 32 KiB output banks. The V1 raster, scene engine, sprites, glyph plane, raster regions and register Blitter are retired, and the `emulator_1` and `emulator_2` profiles survive only for compatibility builds and differential tests. The emulator had drifted from real hardware, so the hardware became the single source of truth. See [mister-compact-v2](../spec/devices/mister-compact-v2.md).

### One raster and palette Copper
One indexed raster, 640 × 480 or 1024 × 768, feeds the scaler. A display Copper list, double-banked and latched at blank, changes palette entries per raster row. Copper moves to anything other than the palette are refused. A drawn raster is published by a flip at blank. The raster may instead be [true colour](#true-colour-raster-owner).

### True-colour raster (owner)
RASTER bits 2–1 select the format: 0 is the indexed raster, 1 is XRGB8888, and 2 and 3 are reserved. Capability bit 5 of `F005C370` advertises it. A true-colour page holds little-endian `0x00RRGGBB` words and reserves 3 MiB in either resolution. The MiSTer scaler reads the front page from VRAM itself, so scanout composes nothing, and the palette, Copper and blitter take no part. The pixel processor draws the back page as numerical word bands through the existing band store, and publication keeps the raster pair and the flip at blank. LIBG2 opens such a session with `AEVUM_G2_TRUECOLOUR`. A desktop wants more than 256 colours, and a VRAM page needs no new write path: buffers in the framebuffer windows would have touched the command processor, blitter, fabric, bridge and scanout. The refit cost was within placement noise. The 8-bit mode is unchanged. RGB565 and the desktop's move to true colour are deferred. See [pp-compute](../spec/graphics/pp-compute.md#true-colour-raster).

### Free-running command lists
Software decides how much work a frame holds, and nothing promises that it fits one blank. The renderer switches lists on COMPLETE and the display flips the finished picture at blank, so a partial frame is never shown. On the board, lists are checked as they execute rather than preflighted (see [Graphics checks live in software](#graphics-checks-live-in-software-owner)). V1's throughput guarantee was traded for flexibility, and the FPGA needs no cost-prediction circuit. See [command-list-v1](../spec/graphics/command-list-v1.md).

### Graphics checks live in software (owner)
The board checks nothing at COMMIT: the metadata walk, the surface checker and the VALIDATING state are gone, and a COMMIT goes straight to PENDING. A running list still refuses bad commands, drops its frame and reports the code and word index, and a target of width 0, height 0 or height above 4096 is refused. A severe fault loses the device. That is a memory error to an engine, an upload drain fault or a scanout error. The device resets its engines, sets the sticky LOST bit (GFX_STATUS bit 11), raises source 10 once, and refuses COMMIT and upload OPEN until software writes GFX_CONTROL bit 2. The kernel treats LOST as an epoch change, and the libraries rebuild with `g2_restore`. VRAM is not cleared, but nothing in it is promised. The kernel keeps one page tracker for every task (`GraphicsCommit`, `GraphicsUploadOpen`), and `LIBG2D.O` checks descriptors for debugging. The bookkeeping had cost about half a pixel processor: the prototype cut the fit from 40,253 to 37,658 ALMs and raised graphics setup slack from +0.377 to +1.181 ns. A program that bypasses the libraries may lose its pixels or the device, but cannot reach memory outside the graphics windows or stop the machine. The full reference model keeps its COMMIT checks and page locks for comparison. See [kernel-v15](../spec/abi/kernel-v15.md) and [mmio-v14](../spec/devices/mmio-v14.md#compact-prototype-device-lost), which still label LOST a prototype.

### Managed TRAM is a cache (owner)
A managed surface names authoritative VRAM, and TRAM caches it as a two-way cache (64 KiB, 64 sets, 512-byte lines on the board). LOAD is advisory: dropping every hint must not change any result, and demand always wins. Explicit scratch keeps its old meaning, and explicit writes reserve their lines. Associativity and line size are invisible to the guest. Explicit residency had caused about tenfold write amplification.

### Automatic band output
Only `ENDB` writes the pixel processor's output band to VRAM. An explicit scratch-to-VRAM `STORE` (0x31) still decodes but fails with recoverable TRANSFER error 7. LOAD, scratch MOVE and VRAM blits remain. No sampled program used STORE, and keeping a single writer fixes the source bank and row layout.

### Four-lane PP64
The pixel processor is one four-lane SIMD array with 256 instruction pairs and 16 registers per lane. It has two levels of fixed-count `REPEAT`/`ENDREP` loops and no arbitrary jumps. Tables T0–T3 serve as functions. Results can be 8, 16 or 32 bits, written to VRAM through automatic `ENDB`. VRAM is where one pass hands off to another pass, to the palette display, or to a one-shot, token-checked CPU download FIFO. The board builds 8 or 12 groups, with 8 by default. More lanes would multiply texture and output demand, so area goes to context storage instead. See [pp-compute](../spec/graphics/pp-compute.md).

### PP64 scheduling
The sampler releases its coordinate unit early, and lookahead never crosses control flow. Signed and wide `TEX` inputs sit behind capability bit 4. COPY gets source and destination step flags behind capability bit 3. There is one compute token per working bank, and no PP, TRAM or board port grows. The measured gains came from scheduling, and wider ports had no complete fit to justify them.

### Separate graphics MMIO, presentation and dispatch
The upload FIFO, the display and timebase, and the command processor each make progress on their own. RELEASE cancels the command processor's walk and keeps VRAM writes already accepted. A FIFO wait had frozen the whole graphics tick, including the path that cancels work.

### Three library layers
Specialist libraries (scene, text, draw) add work to one shared frame through LIBGFXCORE. CORE owns the context, handles, residency, bindings and submission, and accepts versioned pixel programs, with LIBPP as an optional assembler. G2 is the hardware driver: it trusts its inputs and keeps only the ownership and epoch guards. Expert code may drive G2 directly and then owns validity. Several libraries each claiming the device would compete for TRAM and descriptor slots. See [libgfxcore-v1](../spec/abi/libgfxcore-v1.md).

### The V2 libraries offer only what V2 has (owner)
Since 24 December 2026 LIBG2, its driver, LIBGFXCORE and the V2 desktop hold no code for hardware that the board lacks: the second (scene) raster pair and its palette, the presentation overlay, the text overlay, the region table and the glyph plane. Their calls, constants and records are gone, and so are the compatibility builds that programs linked, so no V2-native program opens on `emulator_2`. Benchmarks that read device cost still run there, because the V2 profile reports none. They link the same reduced code from `build/cost/`, which is never installed. Anything beyond the hardware is software that draws into the raster: text comes from the guest font, a text atlas or pixel programs. Calls that could only answer `FAULT_UNAVAILABLE` invited programs to be written around two displays. LIBGFX keeps its old calls because it is frozen, so the kernel keeps what LIBGFX runs on there: the glyph map windows, the scene lease, and screen lending and saving. The glyph map requests that only the V2 desktop used (7, 8, 9 and 18 of the graphics driver) are retired. See [libg2-v1](../spec/abi/libg2-v1.md#v2-hardware).

### Libraries chosen at link time (owner)
A program links either the frozen LIBGFX or the V2-native stack (LIBGFXCORE and G2), and uses one library per graphics claim. A launcher may link both, but a claim uses one. The default SDK and the V2 system objects probe for V2 and return `FAULT_UNAVAILABLE` anywhere else, and `make compat-graphics` builds the one library with the old dispatch, LIBGFX. The kernel links neither library. One support line per library ended the friction of porting the V1 API onto V2.

### LIBGFX is frozen (owner)
The LIBGFX v1 and v2 calls stay as a compatibility layer with unchanged names, arguments and results, and they are never extended. The one exception is `gfx_scene_submit_next`, which pipelines scene submission and exists only in the compatibility build. Every new graphics feature is V2-native. See [libgfx-v3](../spec/abi/libgfx-v3.md).

### Sessions
After `core_close` the same task can open a fresh managed context in the same mode, on the same ownership epoch, and the old handles stay invalid. Direct G2 keeps one session per claim. BASIC drops to the console on STOP and reopens graphics on CONT without giving up its claim.

## Sound

### Private sample store and PCM voices
The sound device owns a private 256 KiB sample store, which the CPU fills through a cursor and data port. It has no PCM DMA ingress. Twelve GUS-style PCM voices with loops and ramps, a filter and a stereo 44.1 kHz mixer complete the device, and IRQ 5 signals sample events. Keeping sample memory private keeps CPU timing independent of how many channels are playing. Timed sample batches exist only in the full C model, so on V2 LIBSND drives MOD effects through its scalar backend.

### Programmable synthesizer
One programmable synth DSP replaces fixed oscillators. It boots into an eight-voice factory instrument and can run one guest instrument in its place. The pipeline runs at 64 MHz with no external memory access, a 24 × 24 multiplier, a private delay buffer and bounded control and effects sections, within about 2,500 ALMs. Programs reach it only through sound MMIO and have a bounded issue budget per audio tick. User code cannot jump, wait or stall PCM. The factory voices have their own 16 × 8 multiplier, and the 24 × 24 multiplier serves user arithmetic and interpolation. Fixed oscillators spent logic on one instrument, and a shared multiplier failed timing in build 69b. The C model implements the same DSP, and tests compare it with the RTL. See [synth-dsp-v2](../spec/devices/synth-dsp-v2.md).

## Storage

### One SCSI-style adapter for every disk (owner)
A SCSI-2-style host adapter in the disk page, from `F0054210`, serves targets 0–15 at LUN 0. Software selects a target, writes a command descriptor block of up to 12 bytes and issues it. The command ends with GOOD, CHECK CONDITION or BUSY, a CHECK CONDITION latches SCSI sense, and completion raises IRQ 3. Every target answers TEST UNIT READY, REQUEST SENSE and INQUIRY, and disks add READ CAPACITY(10), READ(10) and WRITE(10) of up to 32 blocks. The adapter checks only the opcode, the LBA against the capacity, the length and write protection, and the kernel builds correct CDBs. Targets 0–9 are disks: `--disk N=FILE` in the emulator and the menu slots S0–S9 on MiSTer. Each disk is sized by its image, so the fixed 32 MiB disk is gone. A UNIT ATTENTION after a mount makes the kernel drop its cached table and remount. One disk with fixed registers could not name a second disk, and nothing moved data in or out of a running board, while one command model serves any number of disks and later devices. Not built yet: the data link on target 15, which the owner has deferred, and multi-block transfers through COPY on the board, where the CPU moves each block. The v9 registers at `F0054200–F005420C` stay as an alias for target 0 until the owner removes them. See [mmio-v15](../spec/devices/mmio-v15.md) and [kernel-v20](../spec/abi/kernel-v20.md).

### The kernel lives on the boot disk (owner)
The boot stage is a loader. It waits for target 0 to be ready, reads `KERNEL` from its FAT v3 root, relocates the object and calls its entry. When that fails it tries `KERNEL.OLD`, and then halts with `BOOT` and the reasons. It never writes. On MiSTer the core loads `boot0.rom` (the loader) and `boot1.rom` (the MMU microcode, which starts the CPU) by itself, mounts `boot0.vhd` in S0 and remounts the system and user disks it remembers. When target 1 is ready it supplies `/`, target 0 mounts at `/BOOT` and target 2 at `/HOME`, and targets 3–9 mount at `/DISK3`–`/DISK9`. A single disk still boots and mounts at `/`. The board now boots unattended, and a new kernel is installed by copying one file, with `KERNEL.OLD` as the way back.

### FAT-simple file system
The disk has a reserved boot block (magic `C32F`), one allocation table held in RAM, a root directory, and subdirectories stored as files. Entries are 64 bytes, with long names and change stamps. The host tool builds images, and its output is cross-checked byte for byte against the kernel. Files can grow in place, and the format stays simple. One-sector clusters and 16-bit entries still limit a volume to 65,536 sectors, 32 MiB, whatever the disk's size. A successor format is its own decision. See [fat-v3](../spec/disk/fat-v3.md).

### Interrupt-driven sector I/O
The adapter runs one command at a time, asynchronously. A command reserves the 512-byte buffer, the medium decides when it completes, and every final outcome raises IRQ 3. The task making the file call holds the file-system lock and sleeps while it waits, so other tasks run. A fixed latency did not fit real media or an FPGA backing store. See [mmio-v15](../spec/devices/mmio-v15.md) and [mmio-v13](../spec/devices/mmio-v13.md).

## Kernel

### Kernel in C, user environment above it
The kernel is C compiled by `aevumcc`, and it reaches machine operations through `__builtin_…` and `__interrupt` builtins so C mode stays standard. The shell and the programs above it are HolyC32, C and Lisp.

### Programs are ELF objects linked by the kernel
Programs are ELF32 relocatable objects (`e_machine` 0xC032) with one absolute-word relocation type. The kernel is the only runtime linker and resolves imports to shims, which are JMP stubs at `00002000 + 8i`, so kernel functions can move. The cost is one JMP per call. A protected program cannot use the shims. Its stubs push the service number and execute `SYSCALL`, and service *n* is the export at shim index *n*, so there is one numbering. See [elf-v1](../spec/abi/elf-v1.md) and [kernel-v16](../spec/abi/kernel-v16.md#system-calls).

### Preemptive tasks
Up to 64 tasks run at three priorities (system, interactive, background), round robin within a level, with preemption on Timer 0. Each task has a fixed data-stack slot and return-stack slot in the top 2 MiB. A task that traps is killed with a crash record, and the system keeps running. The scheduler saves each task's device-refusal and clock-latch context. Tasks start in flagged refusal mode, and a strict mode delivers a trap that names the refused access. See [kernel-v14](../spec/abi/kernel-v14.md).

### Programs run protected by default (proposed)
The default kernel starts the session, shell commands, pipeline stages and programs launched by path as protected processes in user mode. Each has its own address space, image, globals, heap, stacks and pair page. Stack, image and heap pages are mapped on first touch, which restartable instructions make safe. Supervisor mode is kept for kernel tasks and for designated tests, which a supervisor caller launches with `TASK_RUN_PRIVILEGED`, a flag that no program can inherit or pass on. A bad pointer in a program should end that program and nothing else. The GUI and shell have run this way on the board. See [kernel-v19](../spec/abi/kernel-v19.md#launch) and [kernel-v18](../spec/abi/kernel-v18.md).

### Trapped devices and driver requests
Protected programs reach devices through kernel drivers in the manner of VxDs, so their code runs unchanged. A single-word load or store to a device page faults, and the driver performs it once for the claim owner and resumes. A block move or rectangle operation that faults on a driver page is finished by the driver. What a trap cannot carry goes through one export, `DriverRequest(driver, op, a, b, c)`: each driver keeps its own operation table, and graphics (driver 1) offers PROBE, UPLOAD, RESULT and DOWNLOAD. In user mode `DI` and `EI` do nothing, and a few `RDCTX` selectors (2, 3, 7 and 8–10) are emulated. Any other privileged instruction ends the program. COMMIT and upload OPEN stay kernel calls through the page tracker. A guarded span is no longer atomic for a protected program, though each access is. A program that loses the screen mid-span keeps running and rebuilds. The kernel is the only party that turns user addresses into the physical extents a device consumes, which is the security boundary. Shadow pages for the descriptor windows wait until trap cost is measured to matter. See [kernel-v17](../spec/abi/kernel-v17.md#trapped-devices) and [kernel-v19](../spec/abi/kernel-v19.md#device-requests-and-shared-views).

### Threads share their program (proposed)
`TaskSpawnFn` starts a thread in the caller's program. The leader owns the image and heap pages, and every thread shares them, so function pointers and heap objects stay valid. Each thread has its own stacks at the same virtual addresses, its own trap record and its own pair page. A local's address therefore names a different object in another thread, and data passes through globals or the heap. Ending the leader ends every sibling. Music, the graphics, sound and clipboard clients start threads this way. See [kernel-v19](../spec/abi/kernel-v19.md#threads).

### Pages only, and a libc in every program
The kernel offers only `PagesTake`, `PagesTakeCode` and `PagesGive`. `ld` links a C library into every program, whose buddy allocator grows arenas by doubling, so heap misuse ends only that program. Allocator policy stays out of the kernel.

### Virtual consoles are the only console model (owner)
Every task writes to a kernel virtual console with its own cell grid (a ring of rows), cursor, input queue, foreground task and change counter. The physical text screen mirrors the console being shown. Console 1 is the system console and no task owns it. `ConResize`, `ConCursor` and `ConRows` let the GUI resize panes, draw cursors and repaint only changed rows. A pixel console adds an 8-bit surface with damage tracking. Ctrl+Alt+F1 to F9 show text consoles full screen, and Ctrl+Alt+F12 returns to the GUI, so a hung GUI can always be escaped. The owner ruled out a second console code path.

### Graphics ownership and the raster handoff
Graphics ownership is cooperative and belongs to one task. When that task exits, is killed or traps, the kernel restores the saved display controls and cancels pending work. On V2 the owner can offer its single raster once: a full-screen program claims it through the ordinary acquire path and gives it back with `GraphicsReturn`, and the lender repaints from RAM. Nothing is saved, and `GraphicsLend` HOLD, scene leases and hardware regions are unavailable. There is only one raster, and saving about 2.3 MiB of graphics state did not fit V2.

### Message ports and shared memory
The kernel provides named ports with bounded single-reader FIFOs, sender identity, one reply slot per task, sleep and cleanup. Protocols belong to the programs. Bulk data travels in reference-counted shared RAM buffers. Overflow is refused at once, and a caller never enters a service through a function pointer. GUI operations belong to the GUI program, so services need a transport that can reply. See [kernel-v10](../spec/abi/kernel-v10.md).

### Sessions and SHELL
The kernel boots the session named in `BOOT.CFG` and falls back to SHELL, the lowest point of access. The default image boots the object desktop (`/BIN/GUI`, `DESKTOP=ON`, `THEME=FRIENDLY`), and a separate shell image serves console start-up and kernel-shell tests. Users had got different sessions depending on which image they opened.

### Utilities on the machine
`/BIN` carries file tools, grep, find, hexdump, fsck, help, a pager, a vi-style editor and more, with tests in `/BIN/TST` and demos in `/DEMO`. The machine should be able to develop software on itself.

## GUI

### LIBKIT sends draw commands
LIBKIT records each drawing step as a list of commands (fill, copy, pixels, keyed pixels, style and text) and sends it to the GUI as gui.v1 request 17, `gui_draw`. The GUI copies the list before checking it and runs it on the GPU into the window's texture: fills and copies as GPU commands, pixels through a staging ring, and text batched into one PP band. Where it has no GPU path, such as a lent display or a lost image, it runs the same list in software into its copy of the window. A GUI that knows request 17 never refuses a list later. When it loses a window's image it posts an expose that cannot be lost, and the client redraws. A step longer than the 16 KiB command allocation is sent as several lists and composited only after the last, with at most 250 ms of hold. Since 19 December 2026 (owner), lists run on the GPU in every shown frame, desktop or tiled. A list-drawing tiled pane gets a texture at the next frame start, lists for hidden frames are dropped, and a frame shown again is exposed. A wheel notch in CREATE's code view fell from 15.0M to 2.83M cycles of latency, and TERM gets smooth text in a tile. Classic text is identical on both paths, but smooth text is thresholded in software. Nothing caps the VRAM that tiled textures take yet. See [libgui-v1](../spec/abi/libgui-v1.md).

### Classes are text files, not a settings registry (owner)
The class registry is a folder, `/SYS/CLASSES`, of small text files, one for each class. It stores what a class is: its name and version, where its code runs and at what path, its label and icon, the interfaces it claims and the file suffixes that are its objects. It stores no setting, preference or program state, and nothing at run time writes to it, so installing a class is copying its file in and removing it is deleting it. The object server, `/BIN/OBJSERV`, reads the folder once at start into memory, and again only on a rescan request. A lookup therefore never waits for the disk or for the file system lock that other tasks hold, every request sees one consistent set, and a broken file costs only its own class. The first scan of the 21 shipped files takes 0.28 s of machine time beside the starting desktop, and 0.87 to 1.04 s for 64 files. A rescan on an idle desktop takes 0.20 s and 0.64 s as its caller sees it (`make bench-classes`, three runs, [perf-log](../archive/research/perf-log.md#object-server)). The first scan is over the 0.25 s at which the plan wanted the owner told. No cache was added. A cache file is justified only by a bench, and the text files would stay the truth. See [objects-v1](../spec/abi/objects-v1.md).

### The object server is its own program (owner)
Since 23 December 2026 the class registry is served by `/BIN/OBJSERV` on the port `objects.v1`, not by the GUI, which held it at first. The GUI is the compositor and uses the object server as any program does, so the object system is the same from the command line, with or without a desktop. The kernel starts the server beside the session from `SERVICE=` in `/SYS/BOOT.CFG` and restarts it when it ends. The desktop never waits for it: it posts for a copy of the list, and it starts and works without one. The cost is that the server and the GUI load at the same time. The desktop's first frame comes about 0.27 s later than on an image without the `SERVICE=` line, and the server with its supervisor holds 160 KiB ([perf-log](../archive/research/perf-log.md#object-server)). See [objects-v1](../spec/abi/objects-v1.md) and [the design](object-server-design.md#the-object-server-program).

### Programs draw with surfaces and shapes, not raw images (owner)
Since 23 December 2026 a program loads an image into the desktop once and gets a handle, and its draw lists copy from that surface. Lists also have lines, frames, ellipses, discs and triangles, so that drawing is a set of primitive commands as in GDI or X11 and not a picture the program made. Before, a toolbar icon was drawn into the program's page in RAM and copied to video memory every time it was drawn, and each program kept its own icons. A surface is anything the compositor can draw from. The pixmap is the first kind. The desktop keeps a copy of each surface in RAM, because a full-screen program can take all of video memory, and it also draws from that copy when video memory is short. Surfaces leave video memory before any window's picture. They belong to a window and go when it does, so a program that traps leaves none behind. Sharing the program's own memory with the desktop for as long as the image lives was the alternative, and would have used up the kernel's 32 shared blocks. Shapes have one definition, in integer steps that match the GPU's line command, so both ways of running a list give the same pixels. See [Surfaces](../spec/abi/libgui-v1.md#surfaces).

### A window is a surface in video memory, without pictures in RAM (owner)
Since 24 December 2026 a LIBKIT window has one image, in video memory, that its program draws into with commands. Before, each window also shared two whole pictures with the desktop, 1 MB of RAM at 800 × 640, though icons and CREATE's art no longer needed them. They served the first list after an open, which ran in software, text runs in both fonts, and tiles without video memory. Now the first list runs on the GPU too, such a text run is drawn in a strip of the desktop's own, and a tile without video memory waits with a plain body as a DESKTOP window does. Nothing is lost by having no copy: after a full-screen program the copy was out of date and the program was asked to draw again anyway. A program that wants to draw pixels asks for the two pictures or opens its window with `gui_open`, as PIXEL, MUSIC and LOGO do. Making a drawable surface that a window then shows was the alternative. It would have cost every window a second image in video memory, and it can be added when a program needs a drawable that is not a window. Giving shared memory its pages only when touched was the other, and needs demand paging in the kernel. See [Windows without images](../spec/abi/libgui-v1.md#windows-without-images).

### An object's properties are a program's window (owner)
Since 24 December 2026 a right press on a desktop object opens a menu, and its name and picture are changed in a Properties window. Before, a card of text cells covered the desktop, took all input and could change nothing. The desktop draws the menu itself, from an image in RAM through its staging ring, so quick actions need no window and no video memory and work with twelve windows open. The window is a LIBKIT program, `/BIN/PROPS`, because the desktop does not link LIBKIT and would have needed buttons and text fields of its own. The program never writes a descriptor. It asks the desktop, naming the file and the version it read, so a change made elsewhere is noticed and not overwritten. Objects are named by path there because a broken object may have no ID. Closing without **Save** drops the changes without asking. Deleting objects and renaming ordinary files are left to a file explorer. See [V2 desktop objects](../spec/abi/libgui-v1.md#v2-desktop-objects).

### One file explorer window, and a Trash that is a folder (owner)
Since 24 December 2026 the Files icon opens a file explorer. Before, it listed `/BIN` as text in a terminal, and nothing graphical could rename, copy or delete an ordinary file. The owner chose one window with a tree over a window for each folder, as in OS/2, because many windows become messy, and one window lets a file be dragged onto any folder without a drag between programs. It is a LIBKIT program and not part of the desktop, so slow disks never stop the desktop, but the desktop starts what it opens, as it knows the window limit and reports failed starts. Moving to the Trash is a rename into `/HOME/<user>/TRASH`. It is quick, needs no free space and can be undone, so it does not ask. What cannot be undone always asks, and Return is then not a yes. `/BIN` and `/SYS` cannot be changed from the window, as a guard against slips and not as security. The Table class asks its program for each row it draws, because Tree and List keep copies and hold 64 and 128 items. Choosing several files at a time, drags between windows, file dates, which the disk does not store, and previews are left out. See [Files](software/programs.md#files).

### One button list for each Logo screen
Logo runs full screen without the GUI and in a desktop window, so it draws its own buttons and never needs LIBKIT, the desktop or a mouse (owner). One function, `list_controls`, gives the usable buttons of the current screen, and drawing, mouse clicks and Tab all read it. A new button goes into that list and nowhere else. Before, some buttons could only be used with a mouse. See [logo-v1](../spec/tools/logo-v1.md#buttons-and-keys).

### Window pictures give way when video memory is short
DESKTOP holds twelve windows since 23 December 2026, up from six. Their textures can want more VRAM than there is, and an allocation refused in a frame used to stop the whole desktop. Now minimised windows, windows of hidden frames and covered ones give their textures up first, an open that still finds no room is refused, and a window restored takes the texture of the lowest visible one, which shows a plain body until there is room. What must go is worked out first, by asking the library whether the heap would then hold the new texture (`core_fits`), so none is given up in vain. A window's first draw list runs into the texture it has, so a second one is needed only for a moment and only when there is room for it. Everything else the desktop allocates in VRAM is allocated when it starts, so only window textures can run short. LIBG2 holds 64 asset handles in place of 32. Sharing one allocation among the small fixed images was the alternative, but the device refuses an upload into an allocation that an open frame reads, so they would have blocked one another. See [libgui-v1](../spec/abi/libgui-v1.md#v2-floating-desktop).

## Compiler

### One compiler for C and HolyC32
`aevumcc` compiles a freestanding C99 subset by default (no floating point, no 64-bit integers, no VLAs) and HolyC32 for `.HC` files. It is written in the same subset, reaches the host only through `sys.h`, allocates from arenas and compiles itself. One compiler serves the host cross build and the native build.

### One object per file, with `ld` and `make` on the machine
`aevumcc FILE` writes one ELF object, and whole-program builds sit behind `--compile-all`. `ld` and `make` are written in the compiler's subset and run on host and machine, and `make` compares disk change stamps. Whole-program self-compiles had peaked at about 78 MB, against 3 MB or less per file. See [make-v1](../spec/tools/make-v1.md).

### Values are tracked by default (owner)
The compiler tracks the values it loads and computes, and reuses them for every object that is not tagged. `volatile` and `__shared` objects are read fresh at every use, and `__device` objects are never merged, dropped or reordered. Each value belongs to one storage class, which decides when a held copy dies. `--no-load-reuse` turns reuse off for comparisons.

### SSA by default
Eligible functions are lifted to SSA, then SCCP, GVN with store forwarding, LICM and DCE run on them. Values are allocated to operand registers, temporaries, rematerialisation or frame slots, weighted by loop depth. A per-function guard can choose frame-based code when that is cheaper, and a failed lift falls back to the original body. `--no-ssa` or `make AEVUMCC_SSA=0` selects the frame-based backend, and inlining is opt-in (`--auto-inline`). SSA measured 1.70% fewer clocks and far fewer spills.

### Memory traffic costs for v7
Loads and stores, frame accesses included, cost 20 in the selection weights, and local allocators are capped at 32 positions. SSA is tried on ordinary calls and refused with `step4 boundary` where it would break v7 isolation. These weights guide code selection only. Under v7 a callee sees only its arguments and spills are explicit, so memory traffic costs more than the earlier models assumed.

### Stack-resident locals
A pass after the peephole pass moves up to 12 qualifying 4-byte locals, those whose address is never taken, from frame slots into the operand file. `--no-stack-locals` turns it off. Each moved access costs one clock instead of four or five.

## Lisp

### The Lisp world
A C core built by `aevumcc` interprets the Lisp compiler seed once, and the compiler then rebuilds itself natively. Each kernel task runs one world, with logical processes, a precise, non-moving, incremental collector, conditions and restarts that act before hardware faults, and a relocatable band that boots without recompiling. The text REPL, the debugger and MCP all drive the same world. A person or agent can redefine a function in a live session, and errors land in a debugger instead of killing the task. See [band-v1](../spec/lisp/band-v1.md).

### Device access from Lisp
Lisp links the device libraries through one typed signature table. It converts fixnums and 16.16 values within checked ranges, turns recoverable errors into conditions, and fits long waits into the Lisp scheduler. A band keeps a resource's description, not a live handle. See [lisp-devices-v1](../spec/abi/lisp-devices-v1.md).

## Host, tools and MCP

### C owns hardware, Odin owns the host
C17 owns the only authoritative clock transition and keeps its state opaque, in storage the caller provides. Odin owns allocation, machine control, presentation and transports, and talks to the C model through a versioned ABI of plain integers and pointers. The host inspects state only between clocks. Mirroring CPU state in Odin would make struct layout part of the contract. The C model also holds no disk file: it posts a block request for a host-served disk, and the host answers between edges. See [c-odin-v23](../spec/abi/c-odin-v23.md).

### Clock-exact snapshots
A snapshot is a versioned header, the scalar CPU fields including pending bus requests, and raw memory and device payloads, so a restore needs no replay. The V2 graphics profile does not support full-machine snapshots. A machine with the protected profile adds the MMU state. See [format-v21](../spec/snapshots/format-v21.md) and [format-v22](../spec/snapshots/format-v22.md).

### SDL desktop and headless monitor
Presentation and input live in an optional SDL2 desktop, and a separate monitor gives reproducible headless runs. The desktop schedules guest clocks per 60 Hz frame and must sustain 16 million guest clocks per second on the reference Mac with no audio underruns. Odin schedules wall-clock time and C runs batched clocks. Hardware code stays free of SDL.

### Host debugger
The desktop has a second, CADR-style debugger window. Its panels read the machine only through a debug-view interface, which attach mode reuses. Clocks stop while it is paused, and using it never changes the outcome.

### MCP
The MCP server speaks JSON-RPC over stdio with the 2025-11-25 lifecycle. It is written in Odin over the same machine-control API as the monitor, and one process owns one machine and serialises requests. Machine tools (memory, stepping, breakpoints, stacks, CPU state) and kernel tools (crash reports, tasks, symbols) read only documented records reached through the info block at `00001000`. `console_type` and `console_read` let an agent use the console as a person does, and a versioned record of all 64 consoles lets agents see GUI panes. `--listen` on the desktop and `--attach` on the MCP server let an agent share a running desktop's machine, at most one bounded request per frame, through a socket in a private directory.

## MiSTer board

### Clocking from the PLL
The CPU clock is a PLL output, not a register divided in fabric, and the machine distributes it to every bus participant. Cold reset follows PLL lock and is released through CPU-clock registers. In run 42b, 329 of 338 failing paths had crossed the fabric-divided clock.

### Board synchronisers and the scaler
The compact wrapper passes host reset, the user LED and the disk LED through two-register synchronisers. The MiSTer HDMI scaler's arithmetic is split across extra pipeline stages. The MiSTer template itself is untouched.

### Every boundary is registered
Every clock-domain and chip boundary is registered, and execution never consumes a live device reply. Isolation is checked twice, at elaboration and after fit, even on paths with positive slack. No port or pin grows without a complete fit and measurements to justify it, and experiments stay separate until a full fit passes.

## Open questions

These points were not settled when the page was written.

- Whether the owner accepts ADRs 0073, 0075 and 0077. Their code is built and tested.
- Whether snapshots should leave every disk out. ADR 0074 says so, but the C model still keeps target 0's resident medium in device state.
- How to bound the VRAM that tiled list-drawing panes take.
- Which UART speeds above 921,600 baud the board's data link can sustain, once the link is built.
- How far the kernel's V2 raster handoff goes beyond the one-shot offer in [kernel-v14](../spec/abi/kernel-v14.md).
- The approved CPU upgrades will change branch and divide costs, which the compiler weights do not yet reflect.

## ADR index

| ADR | Now | Where it went |
| --- | --- | --- |
| 0001 | Holds | [CADR-family writable-microcode CPU](#cadr-family-writable-microcode-cpu) |
| 0002 | Superseded by 0009 | [Horizontal microword and pipeline](#horizontal-microword-and-pipeline) |
| 0003 | Holds | [C owns hardware, Odin owns the host](#c-owns-hardware-odin-owns-the-host) |
| 0004 | Holds | [MCP](#mcp) |
| 0005 | Partly holds | [Dispatch and microcode images](#dispatch-and-microcode-images) |
| 0006 | Partly holds | [Memory map and wait states](#memory-map-and-wait-states), [Clock-exact snapshots](#clock-exact-snapshots) |
| 0007 | Partly holds | [A stack machine defined in microcode](#a-stack-machine-defined-in-microcode) |
| 0008 | Partly holds | [Memory-mapped devices as a byte array](#memory-mapped-devices-as-a-byte-array), [Timers and mailboxes](#timers-and-mailboxes), [SDL desktop and headless monitor](#sdl-desktop-and-headless-monitor) |
| 0009 | Partly holds | [Horizontal microword and pipeline](#horizontal-microword-and-pipeline), [Native prefetch and hardware dispatch](#native-prefetch-and-hardware-dispatch); the cached stack became the [Private operand register file](#private-operand-register-file-owner) |
| 0010 | Holds | [Interrupts](#interrupts-at-native-instruction-boundaries), [Interrupt controller](#interrupt-controller), [Startup text console](#startup-text-console), [One compiler](#one-compiler-for-c-and-holyc32) |
| 0011 | Holds | [Kernel](#kernel), [Catchable faults](#catchable-faults), [FAT-simple file system](#fat-simple-file-system) |
| 0012 | Partly holds | [Private sample store and PCM voices](#private-sample-store-and-pcm-voices) |
| 0013 | Superseded by V2 | [V2 is the only graphics hardware](#v2-is-the-only-graphics-hardware-owner) |
| 0014 | Holds | [Host debugger](#host-debugger) |
| 0015 | Mostly holds | [Sessions and SHELL](#sessions-and-shell), [One object per file](#one-object-per-file-with-ld-and-make-on-the-machine), [Utilities](#utilities-on-the-machine); disk microcode bands never built |
| 0016 | Holds | [Fixed ends, one page pool](#fixed-ends-one-page-pool), [RAM size](#ram-size-is-reported), [Pages only](#pages-only-and-a-libc-in-every-program) |
| 0017 | Partly holds | [One raster and palette Copper](#one-raster-and-palette-copper), [CPU priority and list engines](#cpu-priority-and-list-engines), [Graphics ownership](#graphics-ownership-and-the-raster-handoff) |
| 0018 | Holds | [The Lisp world](#the-lisp-world) |
| 0019 | Holds | [MCP](#mcp) |
| 0020 | Partly holds | [Libraries chosen at link time](#libraries-chosen-at-link-time-owner), [Device access from Lisp](#device-access-from-lisp) |
| 0021 | Holds | [Microcoded block operations](#microcoded-block-operations) |
| 0022 | Holds | [Preemptive tasks](#preemptive-tasks), [Timers and mailboxes](#timers-and-mailboxes) |
| 0023 | Superseded by 0074 | [One SCSI-style adapter for every disk](#one-scsi-style-adapter-for-every-disk-owner) |
| 0024 | Holds | [Packed 8+8 instructions](#packed-88-instructions) |
| 0025 | Partly holds | [SDL desktop and headless monitor](#sdl-desktop-and-headless-monitor) |
| 0026 | Holds | [WAITIRQ](#waitirq) |
| 0027 | Holds | [Virtual consoles](#virtual-consoles-are-the-only-console-model-owner) |
| 0028 | Partly holds | [Virtual consoles](#virtual-consoles-are-the-only-console-model-owner), [MCP](#mcp); screen lending and scene leases superseded by the [raster handoff](#graphics-ownership-and-the-raster-handoff) |
| 0029 | Holds; line moves are precise on user faults by 0073 | [Microcoded block operations](#microcoded-block-operations), [Every user instruction is restartable](#every-user-instruction-is-restartable-proposed) |
| 0030 | Superseded by V2 | [Startup text console](#startup-text-console) |
| 0031 | Superseded by V2 | [Free-running command lists](#free-running-command-lists) |
| 0032 | Partly holds; compact backend by 0075 | [CPU priority and list engines](#cpu-priority-and-list-engines), [Sequencer jobs on the compact banks](#sequencer-jobs-on-the-compact-banks-proposed) |
| 0033 | Holds | [Stack exchange](#stack-exchange) |
| 0034 | Holds | [Stack-resident locals](#stack-resident-locals) |
| 0035 (disk) | Holds | [Interrupt-driven sector I/O](#interrupt-driven-sector-io) |
| 0035 (Lisp) | Holds | [Lisp assists](#lisp-assists) |
| 0035 (values) | Holds | [Values are tracked by default](#values-are-tracked-by-default-owner) |
| 0036 | Holds, default changed by 0037 | [SSA by default](#ssa-by-default) |
| 0037 | Holds | [SSA by default](#ssa-by-default) |
| 0038 | Holds; dual-device transition finished; RTL validation of §12 superseded by 0070 | [Two memory pools](#two-memory-pools-owner), [Free-running command lists](#free-running-command-lists), [LIBGFX is frozen](#libgfx-is-frozen-owner), [Libraries chosen at link time](#libraries-chosen-at-link-time-owner) |
| 0039 | Compatibility build only | [LIBGFX is frozen](#libgfx-is-frozen-owner) |
| 0040 | Holds | [Three library layers](#three-library-layers) |
| 0041 | Holds | [Managed TRAM is a cache](#managed-tram-is-a-cache-owner) |
| 0042 | Holds | [Software admits COPY](#software-admits-copy) |
| 0043 | Partly holds | [CPU priority and list engines](#cpu-priority-and-list-engines) |
| 0044 | Holds | [Message ports and shared memory](#message-ports-and-shared-memory) |
| 0045 | Superseded by 0059 | [V2 is the only graphics hardware](#v2-is-the-only-graphics-hardware-owner) |
| 0046 | Partly holds | [Graphics ownership and the raster handoff](#graphics-ownership-and-the-raster-handoff) |
| 0047 | Holds | [Libraries chosen at link time](#libraries-chosen-at-link-time-owner) |
| 0048 | Holds | [Sessions and SHELL](#sessions-and-shell) |
| 0049 | Holds | [Sessions](#sessions) |
| 0050 | Superseded by V2 and 0066 | [V2 is the only graphics hardware](#v2-is-the-only-graphics-hardware-owner) |
| 0051 | Partly holds | [SDRAM controller](#sdram-controller) |
| 0052 | Superseded | [SDRAM controller](#sdram-controller) |
| 0053 | Holds | [Local backpressure](#local-backpressure) |
| 0054 | Holds | [Separate graphics MMIO, presentation and dispatch](#separate-graphics-mmio-presentation-and-dispatch) |
| 0055 | Partly holds; 16 MHz superseded by 0066 | [Clocking from the PLL](#clocking-from-the-pll) |
| 0056 | Holds | [Board synchronisers and the scaler](#board-synchronisers-and-the-scaler) |
| 0057 | Superseded | [SDRAM controller](#sdram-controller) |
| 0058 | Holds | [Automatic band output](#automatic-band-output) |
| 0059 | Holds | [V2 is the only graphics hardware](#v2-is-the-only-graphics-hardware-owner) |
| 0060 | Partly holds, detail by 0061 | [Programmable synthesizer](#programmable-synthesizer) |
| 0061 | Holds | [Programmable synthesizer](#programmable-synthesizer) |
| 0062 | Holds | [Graphics ownership and the raster handoff](#graphics-ownership-and-the-raster-handoff) |
| 0063 | Partly holds | [Libraries chosen at link time](#libraries-chosen-at-link-time-owner) |
| 0064 | Holds | [Four-lane PP64](#four-lane-pp64) |
| 0065 | Holds | [Programmable synthesizer](#programmable-synthesizer) |
| 0066 | Holds; flat address space superseded by the MMU, guest time by 0072 | [Clock and approved CPU upgrades](#clock-and-approved-cpu-upgrades-owner), [The CSC serves the bus](#the-csc-serves-the-bus-owner), [Private operand register file](#private-operand-register-file-owner), [Memory protection](#memory-protection) |
| 0067 ([pp64-evolution](../archive/adr/0067-pp64-evolution.md)) | Holds | [PP64 scheduling](#pp64-scheduling) |
| 0067 ([libkit-draw-commands](../archive/adr/0067-libkit-draw-commands.md)) | Holds; tiled-frame rule amended by 0069 (draw lists) | [LIBKIT sends draw commands](#libkit-sends-draw-commands) |
| 0068 | Holds | [Memory traffic costs for v7](#memory-traffic-costs-for-v7) |
| 0069 ([draw-lists-in-every-frame](../archive/adr/0069-draw-lists-in-every-frame.md)) | Holds (owner) | [LIBKIT sends draw commands](#libkit-sends-draw-commands) |
| 0069 ([resumable-protected-entry](../archive/adr/0069-resumable-protected-entry.md)) | Holds; first-release limits lifted by 0073 | [Resumable user exits and system calls](#resumable-user-exits-and-system-calls), [Memory protection](#memory-protection), [Trapped devices and driver requests](#trapped-devices-and-driver-requests), [Programs are ELF objects](#programs-are-elf-objects-linked-by-the-kernel) |
| [0070](../archive/adr/0070-graphics-checks-in-software.md) | Holds (owner); LOST still labelled prototype | [Graphics checks live in software](#graphics-checks-live-in-software-owner) |
| [0071](../archive/adr/0071-true-colour-desktop.md) | Holds (owner); desktop port and RGB565 deferred | [True-colour raster](#true-colour-raster-owner) |
| [0072](../archive/adr/0072-machine-timebase.md) | Holds | [One machine timebase](#one-machine-timebase) |
| [0073](../archive/adr/0073-user-mode-default-and-restartable-instructions.md) | Proposed; built | [Every user instruction is restartable](#every-user-instruction-is-restartable-proposed), [Programs run protected by default](#programs-run-protected-by-default-proposed) |
| [0074](../archive/adr/0074-scsi-style-io-adapter.md) | Holds (owner); data link and COPY transfers on the board not built | [One SCSI-style adapter for every disk](#one-scsi-style-adapter-for-every-disk-owner), [The kernel lives on the boot disk](#the-kernel-lives-on-the-boot-disk-owner) |
| [0075](../archive/adr/0075-sequencer-jobs-on-compact-dma.md) | Proposed; built, bank ownership ruled by the owner | [Sequencer jobs on the compact banks](#sequencer-jobs-on-the-compact-banks-proposed) |
| [0076](../archive/adr/0076-driver-requests.md) | Holds (owner) | [Trapped devices and driver requests](#trapped-devices-and-driver-requests) |
| [0077](../archive/adr/0077-protected-threads.md) | Proposed; built | [Threads share their program](#threads-share-their-program-proposed), [Trapped devices and driver requests](#trapped-devices-and-driver-requests) |
