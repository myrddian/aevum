<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0054. Separate graphics MMIO, presentation and dispatch

## Decision

Amend [0053](0053-compact-isolation.md) for the compact graphics internals.
In [41e](../../fpga/mister/compact-isolation.md) a FIFO wait stopped
the entire graphics tick, including the path that cancels CP work.
The upload FIFO, display and command processor can make progress
independently. Preserve ordering at the accepted MMIO edge.

| Boundary | Contract |
|---|---|
| Guest | One request held until READY. Only an accepted write changes device state. The existing 70 request and 38 reply bits are unchanged. |
| V2 core | Remove the 4-bit authority input and 2-bit return. The controller decodes the retired staging window locally and returns reason 6. V2 now has 142 input and 231 output bits. |
| Controller | 280 input and 138 output bits. No external stage or release pins. The CP receives cancellation only through dispatch. Copper disable uses its existing register port. |
| CP | The three reply bits are running, complete and failed. The existing 34-bit event stream carries results. Drop unused validation, pending, editable and start outputs and the duplicate verdict, code and index. The adapter has 100 input and 116 output bits. The inner CP has 102 input and 215 output bits. |
| Timebase | The two input bits are guest due and blank due. The four return bits are blank accepted (IRQ6), initialized, start and publish. Hold only a due blank while scanout is busy. |
| Upload | Space throttles a FIFO write. Empty confirms visibility of the last word. Keep the upload pages locked through DRAINING. ABORT and RELEASE stop new pushes and let accepted words drain. |
| Dispatch | Register all seven bits together on the rising graphics edge. The CP samples commit, cancel, permit, replay, front, retire ready and issue hold on the next graphics edge. Hold is a level. The other controls follow the controller's decision for that edge. Clear the register on reset. |

Four graphics clocks separate guest ticks. A RELEASE at F005C0B0
stops replay and discards queued work at acceptance. The next graphics
edge cancels the CP's pending metadata walk. Ignore the last metadata
event in flight. Keep the active list and accepted VRAM writes intact.
The next guest tick already sees the completed handoff. An internal
list failure takes priority over a simultaneous control write, which
retries on the subsequent tick. Only an explicit release disables Copper.

## Other registered boundaries

The graphics address claim remains combinational. All work uses the
70-bit transaction sampled on a graphics clock before the guest tick.
The address map is shared by both decoders. This adds no CPU wait.

The CP adapter owns one registered 45-bit issue word. The walker
advances when the register has space. The selected PP or blitter takes
the word only on its READY edge. A stalled word stays intact. Delivery
and replacement can coincide. The scoreboard counts accepted work
through its completion, including its time in the register.

Scratch arbitration captures each accepted input or map RAM read with
its four lane enables and addresses (64 input or 52 map bits). The
selected resource stays reserved through the reply. This adds one
graphics clock to those reads and the map read before a partial write.
Band RAM timing and all scratch and issue bus widths are unchanged.

In the machine wrapper, cold reset still starts the memory divider
directly. The loaders use asynchronous assertion and a two-edge release
in their own CPU clock domain. No new device ports are required.
