<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0051. Register the compact board SDRAM interface

Run 38c routed a final halfword from DQ through the processor and allowed
DMA state to drive chip select directly. Both failed external timing.
Use a single ordered request slot and a registered reply on the compact
board. Preserve the reference controller's fixed waits on other targets.

## Contract

The optional 8 KiB direct-mapped cache belongs to the controller and
adds no ports. It covers decoded main RAM only. The falling CPU edge
looks up a 32-bit word and its valid bit and tag. The next rising edge
registers the result. A hit completes on the existing one-wait RAM
schedule. A miss follows the ordered slot below. Fill from the full
word on completion even for a narrow read. CPU, DMA and native loader
writes use the same write-through path. Full words update the cache,
partial writes invalidate the indexed entry. Cold initialization clears
validity. Warm reset preserves completed writes. ROM, PCM and MMIO
neither allocate nor return entries. The cache does not bound miss latency.

The [port inventory](../../fpga/mister/compact-ports.md) for `cons32_sdram`
stays at 132 inputs, 92 outputs and 16 bidirectional pins. No added
board pins. The machine owns guest arbitration, the loader and resets.
The controller owns the divide-by-eight CPU clock, the pending request,
both read beats, refresh and all SDRAM outputs. The existing RAM decoder
checks the full byte address, minimum age, alignment and byte lanes.

* On each rising CPU edge the current master holds command, A[31:0],
  data and byte enables until READY. Errors still complete immediately.
  A canceled prefetch may finish inside the controller. Only a matching
  active read can use its response. A write enters the slot on READY and
  drains even across a warm reset. Cold reset discards the slot and
  reinitializes both chips. A hold inhibits new guest transfers.
* The request toggle and payload stay together until the 128 MHz engine
  takes a write or returns a read. Its acknowledgement and assembled
  data are sampled together on the related CPU clock. The slot cannot
  be overwritten during a stall. The CPU sees only registered read data.
* The compact PCM port offers one word until aux_accept on a memory
  rising edge. A store transfers ownership then. A read receives one
  aux_reply with aux_q in that clock domain. No speculative second word.
  The machine ties aux_urgent low. Refresh takes priority at its deadline.
* Select the chip during NOP before ACT. Launch the column command three
  memory clocks after ACT. Register address, masks, both write beats and
  output enable. Forward an inverted clock with a DDR output. At CL3 the
  chip launches read beats 6.5 and 7.5 clocks after ACT launch. Sample
  DQ at clocks 8 and 9, then assemble the word. Check setup against each
  launch and hold against the following launch. See the [SDRAM timing
  sources](../../fpga/memory/README.md).

The [PSX](https://github.com/MiSTer-devel/PSX_MiSTer/blob/main/rtl/sdram.sv)
and [SNES](https://github.com/MiSTer-devel/SNES_MiSTer/blob/master/rtl/sdram.sv)
controllers are design references. The implementation is original.
