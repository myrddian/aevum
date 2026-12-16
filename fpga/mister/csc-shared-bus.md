<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CSC 1 · Option B shared parallel peripheral bus

Selected interface for the [CSC](csc-io.md). This replaces the eight bespoke peripheral links. The [signal manifest](csc-ports.csv) and [physical map](csc-map.md) specify the wires and the addresses. The CPU, CSC, main bus and all four service ports share one 32 MHz clock C. No extra address phase.

## Four identical slots

```text
                         32 MHz CSC
                    registered MMIO bridge
                          │          ▲
              53 shared   │          │ registered response
             request bits │          │ from saved slot
            ┌─────────┬───┴─────┬────┴────┐
            ▼         ▼         ▼         ▼
        0 graphics  1 sound    2 disk    3 system I/O
            └─────────┴─────────┴─────────┘
             one select and 34 reply bits per slot
```

| Slot | Controlled functions | 16-bit local selector |
|---|---|---|
| 0 graphics | V2 control, palette, Copper, edit memory, upload FIFO | bank[2:0] concatenated with word[12:0] from the existing decode |
| 1 sound | GUS and synthesis | zero-extended word[9:0] |
| 2 disk | Sector buffer and registers | zero-extended word[7:0] |
| 3 system I/O | Input, timers, console, text and IRQ registers | A[15:2] zero extended after all global holes and permissions are checked |

Global address recognition, alignment, static access checks and slot selection belong to CSC. Preserve all 32 physical address bits before this step. Device registers, FIFO state, dynamic permissions and completion belong to the selected adapter. Slot 3 alone handles input, timer, console, text and IRQ register effects. Only the currently selected adapter may sample a new command.

## One transaction port

| Wire | Direction at each slot | Bits | Meaning |
|---|---|---:|---|
| mmio_addr | In, shared | 16 | Local selector above, already word indexed |
| mmio_wdata | In, shared | 32 | Write payload on the same edge as address |
| mmio_lanes | In, shared | 4 | Byte enables in physical little-endian order |
| mmio_write | In, shared | 1 | 0 read, 1 write |
| slotN_sel | In, unique | 1 | One C-cycle command strobe |
| slotN_rdata | Out, unique | 32 | Data or refusal detail |
| slotN_status | Out, unique | 2 | Registered terminal code, zero while waiting |

N is 0–3. In the CSV, ALL_SLOTS is one broadcast net group with four consumers. Each slot has 54 incoming and 34 outgoing transaction bits. No device-specific MMIO wait, address-claim or error wires. IRQ events, boot status, advance enables, clocks and private data services are budgeted separately in [the wrapper table](csc-io.md#other-pins-and-wrapper-accounting).

| Status | Response | CSC action |
|---|---|---|
| 00 | Idle or waiting | No completion. Keep the owner if pending. |
| 01 | Success | Use read data or zero on write. |
| 10 | Refused | Bits 2:0 carry reason 1–7, upper bits zero. Restore the refusal mask for CPU reads and report the reason separately. |
| 11 | Hard fault | Ignore data, return fault with reason zero. |

### Edge rules

1. The C-side arbiter accepts one request and saves owner, decoded slot, access and lanes. Local errors and constants can complete in CSC with no slot strobe. Any selected device must have capacity for one command whenever idle.
2. C0 launches the shared request and exactly one registered select. Hold the shared payload unchanged until terminal capture. At C1 the selected adapter consumes the command once. Drop select immediately after C1, including on waits. The saved slot remains valid independently of select. A simple operation may act and register its reply at C1. A waiting adapter keeps its local operation active until its original endpoint accepts it once, then registers the reply. No speculative FIFO pop or repeated write.
3. The selected adapter registers a nonzero status and reply for exactly one C cycle. All other slots drive 00. On the next rising C edge the CSC samples the registered response from the saved slot, clears pending and registers delivery to the saved owner. The owner consumes that completion one edge later. Never OR replies together or sample a live device output at the CPU. No new slot transaction until that completion is consumed.
4. Cancellation after acceptance discards the eventual CPU fetch result and drains the slot. It cannot undo an effect. Quiesce drains the saved owner. Paired reset clears both the pending request and all registered statuses. IRQ collection and sample service continue through waits.

Example measured from the registered slot launch, excluding upstream arbitration and decode.

| C edge | Disk sector read with no wait | Sound command with two wait cycles |
|---|---|---|
| C0 | Launch selector, address and lanes | Launch selector, address, lanes and data |
| C0 falling | Sample the sector RAM address | No bus action |
| C1 | Capture command and register data or refusal | Capture command once, wait |
| C2 | CSC samples reply and registers completion | Wait with select low |
| C3 | CPU consumes completion | Commit once and register reply |
| C4 | — | CSC samples reply and registers completion |
| C5 | — | CPU consumes completion |

Each wait adds 31.25 ns. The disk example requires both half-cycle paths to meet 15.625 ns. If either misses, add a registered RAM read stage and wait a full C cycle. The bus clock stays at 32 MHz. A graphics upload carries address and data together, with no promise of one word per clock.

## Wiring budget

The bridge drives 53 common bits and four independent selects. It receives four 34-bit replies. This gives **193 distinct transaction bits** at that boundary. Summed across all four endpoint port lists the same interface has 352 bits because each consumes the broadcast. The earlier eight bespoke MMIO links had 268 outgoing and 234 incoming declared bits after excluding interrupts, advance and initialization. Grouping five functions inside SYS moves some selection and wiring behind its wrapper. These counts do not measure FPGA pins, routed nets or ALMs.

## Design rationale

[Conventional PCI](https://cdrdv2-public.intel.com/654260/ug_pci.pdf#page=86) and [Apple NuBus](https://vintageapple.org/inside_o/pdf/Designing_Cards_and_Drivers_for_the_Macintosh_Family_2nd_Edition_1990.pdf#page=81) reuse a 32-bit group for address and data in successive phases. They give each participant a common transaction protocol. Their board-level pin economy comes partly from sharing bidirectional wires. [Quartus guidance on internal tri-states](https://cdrdv2-public.intel.com/653789/quartusii_handbook_10_0_1.pdf#page=305) describes conversion to muxes or OR logic. Use explicit unidirectional signals and a registered reply selector on Cyclone V.

Multiplexing the address into a write-data phase would save 21 shared request bits (172 instead of 193). Option B keeps address and data together. There is no mode bit, alternate slot type or additional phase to implement. Verify one-hot delivery, waits, canceled prefetch, IRQ ordering, FIFO pop, byte lanes, mixed CPU/list traffic, reply mux timing and sustained graphics uploads before board use.
