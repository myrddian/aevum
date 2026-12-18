<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0043 · One-list FPGA sequencer

The default MiSTer one-list design executes END, MOVE, COPY, SIGNAL, LOOP and JUMP.
Build with `-ClockWait` to enable WAIT modes 0 and 5. The C model provides the edge oracle
for admitted commands. The full C machine and
optional four-channel MiSTer profile retain the v12 command set.

## List format and service

Reuse the v12 command pair and four-word COPY descriptor so software can supply the same
list to both implementations. COPY selects a descriptor by index. Its two byte addresses,
word count and direction specify the transfer. END (two zero words) terminates the list.
Unsupported opcodes fail after the operand fetch. The CPU does the range and alignment checks
before START and handles byte tails. See [software admission](0042-software-admitted-copy.md).

The executor requests one bus beat at a time. It can gain ownership when the CPU has
neither a current transaction nor a request for the next edge. Once granted, it holds
the request through READY. The next beat competes for a new free slot. A successful
destination write advances progress by one. A bus fault records the failed byte address
and retains the successful word count. The transfer has no dependency on endpoint clocks.

## MMIO

Channel zero starts at `0xF005E100`. Software accesses aligned registers with all four
byte lanes enabled. Addresses are 32-bit byte addresses. Software supplies aligned bases
and counts in the v12 range (1–4096 list pairs and 0–256 descriptors).

| Byte offset | Register | Access |
| --- | --- | --- |
| 00, 04 | List base, pair count | Read/write while inactive |
| 08, 0C | Descriptor base, descriptor count | Read/write while inactive |
| 24 | CONTROL | Write 1 to start, 2 to stop |
| 28 | STATUS | Read state and error code as in v12 |
| 30, 34 | EVENTS, EVENT_ACK | Read sticky bits, write ones to clear |
| 38, 3C | PC, completed words in the current or last COPY | Read |
| 40 | Failing bus address | Read |

Software polls STATUS for completion. Unimplemented register offsets return a bus error.
Reads of configuration expose the implemented address and count bits. START resets PC,
progress and error state. Supported register transactions use the same READY edge as v12.

## RTL interfaces

The executor owns the list registers, COPY state, and the single held data word. The CPU
port wrapper owns the grant and wait age. Software sees the register map above. The
wrapper owns the full address decode and selects the memory request and CPU response.
The memory endpoint receives ordinary word transactions. It supplies the read word and
completion or fault for the granted beat.

In the tables, width is per named signal. Direction is relative to the named module.
The command regression checks these tables against the elaborated module declarations.

### `cons32_single_cpu_port`

| Direction | Bits each | Ports | Producer or consumer and meaning |
| --- | ---: | --- | --- |
| Input | 1 | `clk` `reset` `advance` | Machine clock, synchronous reset and guest edge enable. |
| Input | 1 | `terminal_edge` `cpu_busy_next` | CPU blocks a new list grant on a terminal edge or when it needs the next slot. |
| Input | 2 | `cpu_command` `cpu_waited` | CPU request (idle, read, write) and saturated wait age. |
| Input | 32 | `next_edge` | Low word of the CPU's next guest clock count, used by the WAIT comparator. |
| Output | 1 | `prefetch_hold` | Suppress prefetch on urgent or timed MOVE arbitration and during a stalled beat. |
| Input | 32 | `cpu_address` `cpu_data` | CPU byte address and write word. |
| Input | 4 | `cpu_lanes` | CPU byte enables. Channel register accesses use all four. |
| Input | 1 | `ready` `bus_fault` | Selected memory endpoint completes the presented beat and reports a fault. |
| Input | 32 | `rdata` | Endpoint read payload on successful completion. |
| Output | 1 | `list_owner` `cpu_hold` | Registered bus owner and CPU issue block on a stalled beat or eligible timed MOVE. |
| Output | 1 | `cpu_ready` `cpu_error` | CPU completion and fault indication. |
| Output | 3 | `refusal` | Reason returned to the CPU for a refused register access. |
| Output | 32 | `cpu_rdata` | CPU read result from memory or the selected MMIO register. |
| Output | 2 | `command` `waited` | Shared memory command and wait age for the current owner. |
| Output | 32 | `address` `wdata` | Shared memory byte address and write payload. |
| Output | 4 | `lanes` | Shared memory byte enables. COPY always transfers a full word. |

**143 input bits and 112 output bits.** The standalone fit assigns one physical clock
pin and 254 virtual pins. These counts include both the CPU and memory sides of the wrapper.

### `cons32_single_sequencer`

| Direction | Bits each | Ports | Producer or consumer and meaning |
| --- | ---: | --- | --- |
| Input | 1 | `clk` `reset` `advance` | Machine clock, synchronous reset and guest edge enable from the wrapper. |
| Input | 1 | `complete` `bus_fault` | Wrapper qualifies READY with list ownership. The executor samples the fault on completion. |
| Input | 1 | `reg_read` `reg_write` | Wrapper selects a valid CPU register transaction after address and lane decode. |
| Input | 5 | `regno` | Selected channel register index from the wrapper. |
| Input | 32 | `next_edge` | Private CPU timebase passed through the arbiter for WAIT modes 0 and 5. |
| Output | 1 | `urgent` `timed` | Prepared MOVE priority during arbitration. Timed also blocks a new CPU own request. |
| Input | 32 | `data_in` | CPU payload for a register write, or the memory response during a list read. |
| Output | 2 | `command` | DMA request to the wrapper. Zero is idle, one reads and two writes. |
| Output | 32 | `address` | Byte address presented to the wrapper with the DMA command. |
| Output | 32 | `write_data` | Held COPY word consumed by the wrapper's memory write-data selector on a list write. |
| Output | 32 | `readback` | Selected register value consumed by the CPU response selector on an MMIO read. |
| Output | 3 | `refusal` | Executor's register access refusal reason returned to the wrapper. |

**76 input bits and 103 output bits.** The two 32-bit output data paths have different
consumers. Both terminate inside the wrapper. The guest accesses COPY state solely through
the decoded MMIO bank.

On a rising reset edge the wrapper releases ownership and the executor goes idle. On an
advancing edge the wrapper may grant one list beat if the CPU has a free slot. Address,
command and write payload stay stable while waiting. The executor consumes a completion
only on an advancing edge. A successful write advances progress once. A fault terminates
the list on that edge and makes the failing address readable through MMIO.

## What crosses the CPU and sequencer boundary

The MiSTer COPY subsystem encloses the CPU bus unit, COPY executor, grant logic and
MMIO decoder. The existing standalone wrapper exposes both the CPU-facing and memory-facing
connections so each can be exercised independently.

| Function in the standalone wrapper | Bits | Disposition at the combined boundary |
| --- | ---: | --- |
| Memory request: `address` (32), `wdata` (32), `command` (2), `lanes` (4) | 70 | One selected request goes to the memory map. COPY drives all four lanes. |
| Memory reply: `rdata` (32), `ready` (1), `bus_fault` (1) | 34 | One reply returns to the recorded owner. |
| Current RAM timing input: `waited` (2) | 2 | Keep on the adapter connection while RAM uses external age. A local wait implementation must reproduce the same response edges. |
| CPU request: `cpu_address`, `cpu_data`, `cpu_command`, `cpu_lanes`, `cpu_waited` | 72 | CPU bus unit to arbiter. |
| CPU reply: `cpu_rdata`, `cpu_ready`, `cpu_error`, `refusal` | 37 | Decoder and arbiter to CPU. The three refusal bits describe a CPU MMIO access. |
| Arbitration: `terminal_edge`, `cpu_busy_next`, `cpu_hold`, `list_owner` | 4 | CPU, arbiter and write-snoop logic use these internally. |
| Private WAIT wiring | 33 | CPU next-edge count and separate prefetch hold. Quartus trims the timer path in the default build. |
| Machine control: `clk`, `reset`, `advance` | 3 | Distribute from the clock/reset and execution control logic. |
| **Standalone wrapper** | **255** | **104 memory transaction bits, 2 RAM timing bits, 146 private CPU/arbiter bits and 3 machine controls.** |

The executor owns list and descriptor fetches, PC, word count, direction,
progress and held data. The memory endpoint sees an aligned address and an ordinary bus
operation. For a successful list write to RAM, the CPU's stack/prefetch snoop consumes
the committed address and data internally on the completion edge, as specified by
[bus v8](../../spec/bus/memory-v8.md#edge-phases).

### One word through both sides

A boardless simulation drove the CPU request pins of the one-list wrapper connected to
the RTL SDRAM controller in external-age mode and two chip models. The CPU-side driver
loaded RAM, programmed the list bank and wrote START on edge 0. The trace below follows
the payload after the two command reads and four descriptor reads. Both payload beats
used all four byte lanes. The CPU supplied no competing request in this interval.

| Guest edge | Shared memory transaction | Effect |
| ---: | --- | --- |
| 20 | READ `0x00001000`, age 0, READY low | RAM receives the source address. |
| 21 | Same READ, age 1, READY high; data `0xA55A0033` | The executor captures the word. CPU READY stays low. |
| 22 | Idle | The arbiter grants a fresh slot for the write. A pending CPU request could take this slot. |
| 23 | WRITE `0x00004000`, age 0, READY low | The memory write-data selector drives the held word. |
| 24 | Same WRITE, age 1, READY high | RAM accepts the write. Progress advances to one. |

After END, the CPU-side driver read DONE and progress one through MMIO and independently
read `0xA55A0033` from destination RAM.


### `cons32_single_soc`

The CPU issues ordinary loads and stores to the local channel bank at 0xf005e100–0xf005e17f.
The decoder returns its reply on the CPU bus and drives the downstream command idle.
Address, lanes and data are don’t-care while the command is idle.
CPU accesses elsewhere and granted list transfers share the following downstream port.
The host download stream programs the CPU control and dispatch stores during reset.

| Direction | Width each | Signals | Consumer or producer |
| --- | ---: | --- | --- |
| Input | 1 | `clk` `reset` `cold` `irq` | Guest clock, machine reset, loader cold reset and device interrupt. |
| Input | 1 | `download` `wr` | MiSTer microcode file transfer and word strobe. |
| Input | 27 | `file_address` | Loader validates the full byte offset. |
| Input | 16 | `file_data` | Host file word. |
| Output | 1 | `loaded` | Machine reset controller releases the guest after a valid image. |
| Output | 3 | `phase` | Machine run/stop gating and HALT indicator. |
| Output | 32 | `address` `wdata` | Shared byte address and write payload. |
| Output | 2 | `command` `waited` | Shared bus operation and saturating wait age for the SDRAM responder. |
| Output | 4 | `lanes` | Shared byte enables. |
| Input | 32 | `rdata` | Selected downstream responder's read payload. |
| Input | 1 | `ready` `bus_fault` | Downstream completion and hard error. |
| Input | 3 | `bus_refusal` | Downstream MMIO refusal code. RAM supplies zero. |

**86 input bits and 76 output bits.** The memory-mapped bus uses 109 bits including
refusal and wait age. The other 53 connect the clock, resets, interrupt, execution
phase and microcode loader. The SoC owns COPY write coherence on the committing edge.

## Integrated edge check

The MiSTer regression downloads a microprogram through the production loader. The CPU
builds its list and descriptor with ordinary stores, starts channel zero, polls STATUS
and reads back the destination. The test compares the selected bus and CPU micro-PC,
phase, list state and word progress against the C machine at every guest edge. It
also checks that the snoop fires on each successful DMA write to main RAM.

| Peer and responder | HALT edge | Destination writes |
| --- | ---: | ---: |
| Ordinary RAM, MiSTer SDRAM controller and chip models | 1,687 | 128 |
| v12 graphics scratch, C endpoint replies at the SoC boundary | 1,690 | 128 |

All 245 local MMIO transactions in the RAM run completed with an idle downstream command.
Four DMA reads and four writes overlapped SDRAM refresh. The v12 scratch case uses
the C machine's valid graphics authority and windows. For ordinary RAM the test fixture
rebinds the admitted peer window after START. The CPU, bus arbiter and copy stepping
in the C library run unchanged in both cases.

Reproduce both with `sh fpga/test/mister-machine-test.sh build/memory-demo.c32u`
after building the memory-demo image, or run `sh fpga/test/test.sh`.

## List dispatch and DMA

The list controller fetches the two command words. When the operand completes, it
retires local commands or starts the requested transfer. The DMA unit
fetches COPY's descriptor and alternates source reads with destination writes.
Its last accepted write retires the command in the dispatcher on the same edge.
A new pair fetch competes for the next free bus slot.

One address adder serves list, descriptor and payload accesses. The dispatcher owns
the bus word latch: a successful payload read captures the next write word, and a
bus fault captures the failing address for MMIO. These mutually exclusive uses need
one register. The list PC, opcode validation and MMIO state stay in the dispatcher.

### `cons32_single_dma`

| Direction | Bits each | Ports | Producer or consumer and meaning |
| --- | ---: | --- | --- |
| Input | 1 | `clk` | Guest clock. |
| Input | 1 | `clear_progress` | Reset or accepted list START clears software-visible progress. |
| Input | 1 | `dispatch` | Accepted COPY operand starts descriptor fetch and resets progress. |
| Input | 1 | `step` | Successful advancing completion of this unit's beat. STOP, reset and faults suppress it. |
| Input | 32 | `rdata` | Accepted descriptor or payload word from the shared bus. |
| Input | 30 | `desc_base` | Word-aligned descriptor table programmed through channel MMIO. |
| Input | 8 | `descriptor` | Descriptor index from the fetched command. |
| Output | 30 | `base_word` | Selected descriptor or payload base for the common address adder. |
| Output | 19 | `offset` | Descriptor or payload word offset for that adder. |
| Output | 19 | `progress` | Committed word count for MMIO. |
| Output | 1 | `read_payload` `write_payload` `last_write` | Qualify the shared word latch, write command and command retirement while dispatched. |
| Output | 1 | `burst` | The compact CSC may transfer a complete aligned four-word RAM pair on this read. Disabled in the scalar profile. |
| Output | 32 | `burst_dst` | Physical destination byte address valid with `burst`. |

**74 input bits and 104 output bits.** The compact sequencer passes a paired
request to the CSC. One successful completion advances progress by four
words after the write and snoop. A failed transfer leaves progress unchanged.
The scalar sequencer leaves the two burst outputs unused.
The address equals four times the sum of the selected base and word offset.
The DMA phase is private and only valid after dispatch.

### STREAM decision for the compact FPGA profile

Opcode 4 (STREAM) is excluded. On completion of its operand fetch the dispatcher
reports INVALID, with no descriptor fetch or FIFO action. The same exclusion applies to PUBLISH (opcode 8).

Reconsider STREAM only if a matched Quartus fit shows a low incremental cost within
the existing 600 placed-ALM target for adding the sequencer to the CPU. A candidate
would reuse the DMA read path, reserve a free FIFO slot before issuing a read,
and enqueue the returned word on successful completion. A full FIFO or an empty
producer ring suppresses the request. Include ring bookkeeping, refill arbitration
and FIFO storage in the comparison, and check the service and completion edges
against v12 under CPU contention and SDRAM refresh.

## Compact command extension

The extension uses the shared SoC port. Software checks MOVE
authority and endpoint addresses before START. Each MOVE takes an aligned v12 endpoint
from its header and places the literal operand in the shared write latch. A single
ordinary write completes the command. Endpoint faults record the address and terminate
the list. JUMP loads a pair index. LOOP uses a 16-bit remaining count. Software admits a single active loop.
SIGNAL sets one of 16 sticky local event bits. These local commands retire on operand
completion without requesting another bus beat.

Software polls EVENTS at 0x30 and writes ones at EVENT_ACK (0x34) to clear selected
bits. Bits 16, 17 and 18 record DONE, ERROR and CANCELLED. START clears events and
loop state. The compact profile uses polling for event delivery. STREAM and PUBLISH remain reserved in this profile.

With clock waits enabled, WAIT mode 0 prefetches the next pair and releases it
at the absolute CPU edge. A prepared SIGNAL sets its bit on that edge. A prepared
MOVE gains prefetch priority. Mode 5 arms a timed MOVE. At its requested release
edge the arbiter defers new CPU issue and grants the write as soon as the existing
beat finishes. The CPU's private next-edge count is the low word of its existing
clock counter plus one. It crosses only the CPU-to-arbiter and arbiter-to-dispatcher
boundaries. The external SoC contract is unchanged. Software supplies armable,
well-spaced targets and valid adjacent commands.

### Command timing checks

The CPU programs the channel over local MMIO in all three cases. The reference
fixture gives the C model access to voice 0 before starting the list. The CPU
then polls the event bits, reads the voice register and acknowledges bit 15.
The comparison checks bus transactions, CPU phase and micro-PC, list PC, events,
state and progress on every advancing edge.

| Configuration | Observed result | HALT edge |
| --- | --- | ---: |
| Compact, C bus responder | Three MOVEs, counted backward branch, JUMP, SIGNAL and event acknowledgement | 1,597 |
| Clock waits, MiSTer audio and SDRAM | SIGNAL on edge 520, release at 720 and timed MOVE completion at 721 | 1,761 |
| Clock waits, overlapping CPU read | CPU read starts at 718, completes at 719, timed MOVE completes at 720 | 1,760 |

The timing cases also exercise ordinary WAIT followed by MOVE and JUMP. The full
clock-wait profile supplies two CPU-edge modes. Device-clock modes require their
respective timebases and are outside this profile.
