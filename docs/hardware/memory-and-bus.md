<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Memory and the bus

The bus connects the ÆVUM 32 CPU to main RAM, the boot ROM and the memory-mapped devices. It uses one
flat 32-bit physical address space. The CPU is the main bus master. Two list engines, which do
direct memory access (DMA), take bus slots when the CPU leaves them free. On the MiSTer board one
block, the central service controller (CSC), owns this bus. The CSC decodes addresses, keeps a RAM
cache shared by every master, runs both list engines, serves four peripheral slots and talks to the
SDRAM controller. Graphics has a second, private memory pool that no CPU address reaches.

![The 32-bit physical address map, with main RAM and the kernel layout at the bottom, devices at F004B000, the graphics window at F0250000 and ROM at FFFE0000, and VRAM, TRAM and sample RAM drawn to the side because the CPU cannot address them](../diagrams/memory-map.svg)

## Two memory pools

The machine has two pools of memory. No transaction crosses from one pool to the other
([decision](../decisions.md#two-memory-pools-owner)).

| Pool | Memory on MiSTer | Holds | Who reaches it | Timing |
| --- | --- | --- | --- | --- |
| CPU pool | SDRAM | Main RAM, the sound device's 4 MiB sample RAM and the ROM image | The CPU and the list engines through the CSC. The sound device reads samples through its own PCM port | Fixed by the bus contract |
| VRAM pool | DDR3 | Raster pages, surfaces, tilesets, maps | The graphics engines and the display scanout only | Elastic, bounded by the graphics cost model |

- **No CPU address reaches VRAM.** VRAM has its own byte addresses, from 0 to `VRAM_SIZE − 1`.
  They appear only in graphics descriptors and upload registers. VRAM holds 16 MiB on the board.
- **No CPU address reaches TRAM**, the graphics engines' local block RAM. The input TRAM (64 KiB) is a
  managed two-way cache, and the `LOAD` command is only a hint about what to keep there. Map TRAM is
  16 KiB and output TRAM is two 32 KiB banks.
- **RAM reaches VRAM only through the upload window.** The CPU writes words to `F0270000`, a
  write-only window, and they enter a 16-word FIFO inside the graphics device. The device drains the
  FIFO into VRAM through its own DDR3 port. Nothing moves from VRAM back to RAM. Pixels that the CPU
  draws become uploads, and copies inside VRAM use the graphics command processor. See
  [the upload window](../../spec/devices/mmio-v14-upload.md).
- **Sample RAM is a private partition** of the same SDRAM, 4 MiB, placed after main RAM and before
  the ROM image. The CPU fills it through a byte cursor at `F005B000` and a data port at `F005B004`,
  and the twelve PCM voices read it over the PCM port. It has no CPU alias.

This split keeps CPU timing deterministic: the CPU is the only master that can hold the CPU pool's
request slot for long, while graphics gets burst access to the large DDR3 part.

## The address map

The CPU's address map is defined by [bus memory v9](../../spec/bus/memory-v9.md). Each range has a
fixed number of wait clocks before READY. An access takes the wait clocks plus two: one to issue and
latch, one to complete ([decision](../decisions.md#memory-map-and-wait-states)).

| Range | Contents | Access | Wait clocks |
| --- | --- | --- | ---: |
| `00000000` to `RAM_SIZE − 1` | Main RAM | Read and write, any byte lanes | 1 |
| `RAM_SIZE` to `F004AFFF` | Unmapped. Includes the retired framebuffer at `F0000000` | Returns ERROR | 0 |
| `F004B000–F005FFFF` | Memory-mapped devices | Per device | 0 |
| `F0250000–F02BFFFF` | Graphics block-RAM window | Per region | 1 |
| `FFFE0000–FFFFFFFF` | Boot ROM, 128 KiB | Read only | 2 |
| Everything else | Unmapped | Returns ERROR | 0 |

An unmapped address, a misaligned word, an access with no byte lanes or a write to ROM never
reaches a device. The bus answers ERROR on the first reply, which the CPU turns into a fault.
A device can also refuse an access with a reason code (direction, width, value, busy, full, locked or
sealed). A refused read returns `FF` in each enabled byte. The CPU traps on a refusal or reports it,
depending on the task's refusal mode. [Peripherals v14](../../spec/devices/mmio-v14.md) gives the codes.

### Device registers

The device range `F004B000–F005FFFF` holds these blocks on the board. The
[CSC address table](../../fpga/mister/csc-map.md) is the exact list of words, holes and access widths.

| Base | Block | CSC slot |
| --- | --- | --- |
| `F0050000` | Palette, 256 entries | 0, graphics |
| `F0051000` | Input event FIFO | 3, system I/O |
| `F0052000` | Timers 0 and 1 | 3, system I/O |
| `F0054000` | Block medium page: the 512-byte buffer (`F0054000`), the v9 disk registers (`F0054200`) and the I/O adapter (`F0054210`–`F005422C`) | 2, disk |
| `F0056000` | Startup console mode, cursor and style | 3, system I/O |
| `F0057000` | Text RAM, 80 × 30 cells | 3, system I/O |
| `F005A000` | Interrupt controller: pending, enable, acknowledge | 3, system I/O |
| `F005B000` | Sound: sample cursor, twelve PCM voices, synthesizer | 1, sound |
| `F005C000` | Graphics V2 registers, Copper control, upload control | 0, graphics |
| `F005D000` | `RAM_SIZE`, read only | Answered by the CSC |
| `F005E018` | `SYSTEM_FEATURES`, read only, reads 24 on the board | Answered by the CSC |
| `F005E100`, `F005E180` | List engines 0 and 1 | Inside the CSC |

The reference model also has mailboxes at `F0055000`. The board's CSC does not decode them, so they
answer ERROR there.

### Graphics block-RAM window

What is left of the old CPU-mapped graphics memory is a small window of block RAM inside the
graphics device. Each region keeps one wait clock.

| Range | Contents |
| --- | --- |
| `F0258000–F025BFFF` | Copper banks 0 and 1, 8 KiB each. Edit the bank that is not active |
| `F0260000–F0263FFF` | Descriptor bank, 256 slots of 16 words |
| `F0264000–F0264FFF` | Command-list bank, 1,024 words |
| `F0270000–F027FFFF` | Upload window. Aligned full-word writes only, and the address within the window is ignored |

On the board the glyph memories, the scene palette and the scene Copper banks are retired. The
CSC refuses them with reason 1 and never routes them to RAM.
[MiSTer compact V2](../../spec/devices/mister-compact-v2.md) is the contract for the board.

### RAM size

`RAM_SIZE` at `F005D000` reports the size of main RAM in bytes. It is a whole number of MiB, at
least 16 MiB, and the C model accepts up to 256 MiB. The board reports 32 MiB (`02000000`), built
with `RAM_BITS=25`, and the V2 emulator defaults to the same size. A 16 MiB RTL profile
(`RAM_BITS=24`) remains for tests ([decision](../decisions.md#ram-size-is-reported)). Software
never assumes a size: the kernel reads `RAM_SIZE` at boot and places its top-of-RAM structures from
it. It is physical capacity, never a bound on a user pointer.

## Kernel memory layout

Both ends of RAM are fixed, and everything between them is one pool of 4 KiB pages
([decision](../decisions.md#fixed-ends-one-page-pool)). Let `T` be `RAM_SIZE`.

| Range | Use |
| --- | --- |
| `00000000–00000FFF` | Null page, filled with `FFFFFFFF`. A call through a null pointer traps |
| `00001000–000010FF` | Info block, the one fixed address that debuggers and the MCP server read |
| `00002000–00003FFF` | Kernel shims: 1,024 JMP stubs of 8 bytes, one per exported kernel function |
| `00004000` to `__kernel_start` | Page pool. Code and file buffers take the lowest run that fits, heaps the highest |
| `__kernel_start` to `T − 200000h` | Kernel text, data and BSS, then the 1 MiB system heap |
| `T − 200000h` to `T − 100001h` | 64 data-stack slots of 16 KiB, one per task |
| `T − 100000h` to `T − 1` | 64 return-stack slots of 16 KiB, one per task |

Placed memory cannot move, so taking code from one end and heaps from the other is the main defence
against fragmentation. The kernel offers only page calls (`PagesTake`, `PagesTakeCode`, `PagesGive`);
each program's own C library manages its heap. The layout is specified in
[kernel ABI v2](../../spec/abi/kernel-v2.md#memory-map) and still holds in the current
[kernel ABI v20](../../spec/abi/kernel-v20.md). The page tables of protected programs and the frames
mapped into them come from the same page pool.

### A program's address space

A program in user mode sees a 4 GiB virtual address space of its own. The MMU maps each of its
4 KiB pages to a frame of main RAM, so the program's view does not depend on the installed RAM
size. Every page not listed below is absent, including device addresses, which the kernel's drivers
handle ([kernel v18](../../spec/abi/kernel-v18.md#address-map),
[kernel v19](../../spec/abi/kernel-v19.md#additional-mappings)).

| Virtual range, end excluded | Use |
| --- | --- |
| `00000000–00002000` | Unmapped guard, page zero included |
| `00002000–00004000` | Shared read-only executable slots and stubs for kernel calls |
| `00010000–00300000` | Small image, from the low end |
| `00300000–00400000` | Parameters, pair heap, arguments and the two bounded stacks |
| `00400000–00800000` | Pair reservations |
| `00800000–00C00000` | Sequencer DATA views, 1 MiB per bank |
| `01000000–30000000` | Large image |
| `30000000–40000000` | Shared memory, console pixel views and reserved read-only views |
| `40000000–F0000000` | Private heap reservations, highest address first |

The kernel maps stack pages on first touch and repairs the fault. Threads of one program share its
mappings and have private stacks.

## The central service controller

![The CPU and two list engines feed the CSC arbiter, which decodes each physical address and answers from the shared RAM cache, the SDRAM controller or one of four peripheral slots through registered replies; the sound slot has a PCM port into the SDRAM controller, and the graphics slot's upload FIFO feeds DDR3 VRAM](../diagrams/bus-csc.svg)

The CSC is the board's bus. It owns physical decode, the shared RAM cache, both list engines, the
four peripheral slots, the memory request port and interrupt collection
([decision](../decisions.md#the-csc-serves-the-bus-owner)). The CPU, the CSC and all four slots run
on one 32 MHz clock from the PLL. Graphics and the synthesizer run at 64 MHz, and the SDRAM controller
and PCM port at 96 MHz. These clocks are related outputs of one PLL: two graphics clocks and three
memory clocks per CPU clock.

### One transaction at a time

1. **Grant.** When idle the CSC holds a registered grant high. The CPU's request is accepted on the
   one rising edge where grant and a nonzero command are both present. The CPU presents a physical
   byte address, four byte lanes and write data together.
2. **Arbitration.** The CPU wins any edge it bids on. A list engine takes the slot only when the
   CPU's command is idle. When both lists are waiting, they alternate on completed words. Once a
   transaction is accepted, the CSC holds it through all its waits. Only one transaction is in
   flight.
3. **Decode.** The CSC decodes the full 32-bit address before it narrows it to a local word
   number. Holes, bad lanes, retired ranges and list accesses to list registers fail here, and no
   device sees them.
4. **Service.** A RAM read that hits the cache answers from the cache. A RAM miss or store goes to
   the SDRAM controller. A device access goes to its peripheral slot. Constants such as `RAM_SIZE`
   are answered inside the CSC.
5. **Reply.** Data, fault and refusal reason arrive together in one registered `cpu_done` pulse.
   The CPU never consumes a live device output, so device timing cannot reach the CPU's critical
   paths ([decision](../decisions.md#every-boundary-is-registered)).

Stores, device accesses and list operations are never speculative. A successful store commits
once, and later reads see it in order. The CPU can withdraw a speculative instruction prefetch only
before acceptance; after that it drains and discards the reply.

### The shared RAM cache

| Property | Value |
| --- | --- |
| Size | 8 KiB of data: four word banks of 512 words |
| Organisation | Direct-mapped, write-through. Index is address bits 12–2, tag is the RAM bits above 13 |
| Users | The CPU and both list engines share the same tags |
| Fill | A read miss fetches a 16-byte line from SDRAM and fills all four banks |
| Stores | A full-word store installs the word. A partial store invalidates it |
| Not cached | ROM, PCM traffic and device registers |

A RAM read hit is registered on the acceptance edge and the CPU takes it one edge later. On a hit,
the CSC can also accept the CPU's next sequential instruction read on the same edge. A miss waits
for SDRAM, and a refresh, PCM traffic or a list transfer already in progress can stretch it.

The CPU has its own instruction cache and a write-back data cache. The CSC keeps them coherent: before
a list reads RAM it probes the CPU for dirty words, and after a list writes RAM it tells the CPU which
words and instruction line to invalidate. A list beat completes only after the CPU acknowledges.

### Peripheral slots

The four slots share one parallel bus with 53 request bits: a 16-bit local selector, 32 data bits,
four lanes and a read or write bit ([csc-shared-bus](../../fpga/mister/csc-shared-bus.md)). Each slot
has its own select line and a 34-bit reply (32 data bits and a 2-bit status: waiting, success,
refused, fault).

| Slot | Device |
| --- | --- |
| 0 | Graphics V2: registers, palette, Copper, banks, upload FIFO |
| 1 | Sound: PCM voices and synthesizer |
| 2 | Disk: sector buffer and registers |
| 3 | System I/O: input, timers, console, text RAM, interrupt controller |

The selected slot samples a command once, holds it locally while it waits, and registers exactly one
reply. The CSC captures that reply on the next edge, and the CPU takes it one edge after that. A
device that answers at once is done three edges after launch, plus arbitration and decode. Each
device wait adds one 31.25 ns clock.

### Local backpressure

A stalled device holds back only accesses to itself
([decision](../decisions.md#local-backpressure)). Upload FIFO backpressure delays the write that
found the FIFO full. Other devices, interrupt capture, the synthesizer, the PCM port and SDRAM refresh
keep running. Graphics start-up holds the CPU and the lists only once per machine reset, until the
first ready signal has passed through two CPU-clock registers. A later loss of graphics readiness
cannot reset or stall the rest of the machine.

## List engines

The two list engines are small DMA sequencers inside the CSC
([decision](../decisions.md#cpu-priority-and-list-engines)). Each is started on its own and runs a
list of two-word instructions from RAM. A list write looks like a CPU write to the device that
receives it. A list reaches any physical address, so the kernel owns both banks. Programs submit
DMA as kernel sequencer jobs (below).

| Register bank | Base |
| --- | --- |
| List 0 | `F005E100` |
| List 1 | `F005E180` |

| Offset | Register |
| --- | --- |
| `00`, `04` | List base and pair count |
| `08`, `0C` | Descriptor table base and count |
| `24` | Control: 1 launches, 2 stops |
| `28` | Status: idle, accepted, running, done, cancelled or failed, and the error kind |
| `30`, `34` | Events (done, error, cancelled, and 16 signal bits) and their acknowledge |
| `38`, `3C`, `40` | Program counter, progress and fault address |

Bits 31–28 of an instruction's first word hold the opcode:

| Opcode | Instruction | Effect |
| ---: | --- | --- |
| 0 | END | Finish the list |
| 1 | MOVE | Write the second word to `F0000000` plus the 28-bit argument |
| 3 | COPY | Copy words as described by descriptor 0–255 |
| 5 | SIGNAL | Set one of the low 16 event bits |
| 6 | LOOP | Jump to a pair index a counted number of times |
| 7 | JUMP | Jump to a pair index |

A COPY descriptor holds two byte addresses, a 19-bit word count and a direction bit. A list can hold
up to 8,191 pairs and 256 descriptors. Both lists share IRQ 8, and there is no pending register for
it: the kernel reads the EVENTS register of each bank that holds a job. There is no timed WAIT, no
private PCM path and no system disk channel. [MiSTer compact V2](../../spec/devices/mister-compact-v2.md#dma)
has the full encoding.

**Sequencer jobs.** The kernel runs its sequencer jobs (`SeqOpen`, `SeqData`, `SeqWait` and the
rest) on the two banks, one job per bank. The hardware has no generation, authority or bounds
registers, so the kernel keeps them in a shadow and checks each job once at open: every opcode and
jump target, every MOVE target against the job's authority, and every COPY descriptor against the
job's private DATA allocation and the allowed device endpoints. A job that passes runs at the
engine's full speed. A program that stores to a bank's START is terminated
([ADR 0075](../../archive/adr/0075-sequencer-jobs-on-compact-dma.md),
[kernel v17](../../spec/abi/kernel-v17.md#sequencer-jobs)).

**Software admits COPY.** The hardware moves aligned whole words and has no checks beyond decode.
Software checks each descriptor's alignment, extent, direction and authority before it starts a list.
Byte tails and odd lengths stay on the CPU
([decision](../decisions.md#software-admits-copy)). When both ends are 16-byte aligned in RAM and
at least four words remain, a COPY reads and writes whole lines, and progress advances by four
words after the CPU snoop. Progress counts only completed writes.

## The SDRAM controller

The memory service takes one ordered request at a time from the CSC and gives a registered reply
([decision](../decisions.md#sdram-controller)). The controller, `cons32_psx96.sv`, is adapted from
the MiSTer PSX core's SDRAM controller.

| Property | Value |
| --- | --- |
| Clock | 96 MHz, three memory clocks per CPU clock. A phase-shifted 96 MHz output drives the SDRAM pin clock |
| Layout | SDRAM byte offsets: main RAM at `00000000–01FFFFFF`, sample RAM at `02000000–023FFFFF`, ROM backing at `02400000–0241FFFF`. The 36.125 MiB need the dual-chip SDRAM module |
| Mode | CAS latency 2, burst length 2, sequential |
| Line read | Four back-to-back BL2 reads: 16 bytes, low half of each word first |
| Writes | Single-column writes, up to eight for a 16-byte line; the last command auto-precharges |
| Refresh | Every 700 memory clocks (7.3 µs), handled inside the controller |
| Start-up | About 200 µs of power-up, then mode set on both chips |
| Capture training | At cold start the controller writes a marker pair to column 0 of each chip and reads it back to learn whether the first halfword arrives a clock early. It then picks the right beat on every read |
| Prefetch | After sequential line reads, the port fetches the next 16-byte line inside a 2 KiB stripe. A matching store invalidates it |

The controller also serves the sound device's PCM port. That port moves one 32-bit word per accept
at 96 MHz, keeps one read outstanding and never speculates. No bus lock can hold it off, so samples
keep flowing while the CPU waits on a slow device. PCM readback tests use distinct halfwords, so a
duplicated beat fails.

The guest-visible refresh rule in [bus memory v9](../../spec/bus/memory-v9.md#refresh)
(`REFRESH_MIN` 64 and `REFRESH_DEADLINE` 112 edges) is how the reference model places refresh on
exact edges. The board's controller refreshes on its own schedule, which software sees only as a
longer RAM miss.

## Timing on the board and in the model

The C17 reference model and the emulator time the CPU at 16 MHz and follow bus memory v9 edge for
edge: three edges for a RAM access, two for a device register and four for a ROM read. A replay
places every access and refresh on the same edge.

The board runs the CPU at 32 MHz and keeps its own timing. A RAM cache hit is close to the model's
one wait clock. A cache miss, a device that waits or a list transfer in progress takes longer. The
board does not promise edge-exact agreement with the model, so performance work uses benches on each
target rather than cycle counts from the other.

## Memory protection

The CPU's memory management unit (MMU) checks user accesses before they reach the bus. Everything
the CSC sees is a physical address: the cache, both list engines and all decode work on physical
addresses, so protection never slows physical bus service
([decision](../decisions.md#memory-protection)). User page zero always faults, and no user mapping
can reach ROM or devices. The MMU's page-table walker reads its tables over the CPU's own bus port.
The tables live in main RAM and lists must not touch them. The kernel runs physically in supervisor
mode and starts every program in user mode in its own address space. [The CPU page](cpu.md) covers
translation in depth; [the split CPU's MMU notes](../../fpga/processor/split/mmu.md) hold the RTL
contract and [protected profile v1](../../spec/microarchitecture/protected-profile-v1.md) the C
model's.

## Planned

These items are approved and not finished.

- **SDRAM freeze.** The hardware specification freezes once the SDRAM work is settled. The
  refresh constants in bus memory v9 are marked provisional until the board is measured.
- **CPU upgrades.** The branch predictor, radix-4 divider and five-stage pipeline change CPU timing.
  They do not change the bus or the CSC contract.

## Where it lives

| Part | Path |
| --- | --- |
| Bus contract | [spec/bus/memory-v9.md](../../spec/bus/memory-v9.md) |
| Device map | [spec/devices/mmio-v15.md](../../spec/devices/mmio-v15.md), [spec/devices/mmio-v14.md](../../spec/devices/mmio-v14.md), [spec/devices/mmio-v14-upload.md](../../spec/devices/mmio-v14-upload.md) |
| Board contract | [spec/devices/mister-compact-v2.md](../../spec/devices/mister-compact-v2.md) |
| Kernel layout | [spec/abi/kernel-v2.md](../../spec/abi/kernel-v2.md), [spec/abi/kernel-v18.md](../../spec/abi/kernel-v18.md), [spec/abi/kernel-v19.md](../../spec/abi/kernel-v19.md), [kernel/memory.c](../../kernel/memory.c), [kernel/slots.c](../../kernel/slots.c), [kernel/protected/](../../kernel/protected/) |
| Kernel DMA jobs | [kernel/seq_bank.c](../../kernel/seq_bank.c), [kernel/seq_admit.c](../../kernel/seq_admit.c) |
| C model: RAM and ROM | [hardware/memory/bus.c](../../hardware/memory/bus.c), [hardware/include/cons32.h](../../hardware/include/cons32.h) |
| C model: devices and refresh | [hardware/devices/bus.c](../../hardware/devices/bus.c), [hardware/cpu/refresh.h](../../hardware/cpu/refresh.h) |
| C model: list engines | [hardware/cpu/list_engine.c](../../hardware/cpu/list_engine.c), [hardware/cpu/list_compact.c](../../hardware/cpu/list_compact.c) |
| CSC RTL | [fpga/processor/compact/cons32_csc.sv](../../fpga/processor/compact/cons32_csc.sv), [cons32_csc_decode.sv](../../fpga/processor/compact/cons32_csc_decode.sv), [cons32_csc_cpu.sv](../../fpga/processor/compact/cons32_csc_cpu.sv), [cons32_cache_bank.sv](../../fpga/processor/compact/cons32_cache_bank.sv) |
| List engine RTL | [fpga/io/compact/cons32_compact_seq.sv](../../fpga/io/compact/cons32_compact_seq.sv) |
| SDRAM RTL | [fpga/memory/compact/cons32_psx96.sv](../../fpga/memory/compact/cons32_psx96.sv), [cons32_psx_port.sv](../../fpga/memory/compact/cons32_psx_port.sv) |
| Board wiring | [fpga/mister/compact/cons32_machine.sv](../../fpga/mister/compact/cons32_machine.sv) |
| CSC design notes | [fpga/mister/csc-io.md](../../fpga/mister/csc-io.md), [csc-map.md](../../fpga/mister/csc-map.md), [csc-shared-bus.md](../../fpga/mister/csc-shared-bus.md) |
| Host | [simulator/machine/config.odin](../../simulator/machine/config.odin), [spec/abi/c-odin-v23.md](../../spec/abi/c-odin-v23.md) |
| C tests | [tests/components/cpu_memory_test.c](../../tests/components/cpu_memory_test.c), [cpu_refresh_test.c](../../tests/components/cpu_refresh_test.c), [cpu_list_compact_test.c](../../tests/components/cpu_list_compact_test.c) |
| RTL tests | [fpga/test/compact/csc_test.sv](../../fpga/test/compact/csc_test.sv), [psx_test.sv](../../fpga/test/compact/psx_test.sv), [psx_copy_test.sv](../../fpga/test/compact/psx_copy_test.sv) |
| Host tests | [simulator/machine/ram_size_test.odin](../../simulator/machine/ram_size_test.odin) |
