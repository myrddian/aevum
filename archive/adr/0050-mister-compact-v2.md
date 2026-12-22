<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0050. Select the compact V2 board at build time

## Decision

Offer the [compact V2 profile](../../spec/devices/mister-compact-v2.md) alongside the original FPGA build. Preserve the emulator, its snapshot format and the original device profiles. Use the same native v6 boot images. This decision scopes the changes to [ADR 0038](0038-graphics-v2-contract.md) and [ADR 0043](0043-copy-only-fpga.md) to one board configuration.

## Reasons

The full device preflights a command list before execution. A second walker and its handoff cost logic on the Cyclone V. The compact CP checks during execution. The producer must construct valid work and recover from an error after start. Two distinct outcomes have to remain observable, start and publication. A bad list may leave partial VRAM writes.

The console runs on the existing VGA input to the scaler. A single raster, its palette and Copper feed the alternate framebuffer input. A library may keep a scene layout for another machine without declaring a scene to this one. Software can render fonts and composite layers into VRAM.

The shared bus carries CPU and list accesses. The PCM engine owns its voice storage and uses a private sample port. Removing a dedicated streaming path changes the sound ABI. Software must select this profile explicitly before touching that layout.

## Boundary and ownership

* CPU and lists present a 32-bit byte address, 32 data bits, four byte enables and a two-bit command. The shared return has 32 data bits, ready, fault and three refusal bits. The arbiter owns the list grant, two-bit age and pending transfer. A completed list store snoops the CPU only for main RAM. An address above RAM must never alias its low 24 bits.
* The video port consumes those 70 forward bits plus list ownership, returns select, ready, fault, three reason bits, 32 data bits, pause, initialized and three interrupts. These are 71 input and 43 output bits plus graphics and guest clocks and two reset inputs. The DDR port and scaler are separate. The port samples a guest falling edge in the graphics clock domain and holds the reply to the next guest rising edge. A pause keeps the guest still while memory service continues.
* The display driver owns a 29-bit DDR word address, 8-bit beat count, read, write, 64-bit data, eight enables and clock. The return carries busy, valid and 64 data bits. The scaler consumes enable, five format bits, two 12-bit dimensions, a 32-bit base, 14-bit stride and force blank. It returns vertical blank and low latency. The controller reserves the next output until a scaler blank and releases the old buffer after the switch.
* System I/O owns text mode, cursor, style and CPU readback. A one-bit mode signal crosses through two graphics clock registers. Selection changes during scaler blank. The display mirror consumes rising guest writes with 11 index bits, four lanes, 32 data bits and a write strobe. The two clocks give 50 input bits. It produces 24 RGB bits, horizontal sync, vertical sync and data enable on the video clock. These 27 bits replace the existing startup video. No extra board pins are needed.
* Sound accepts a request, write bit, 12-bit offset and 32-bit data. Ready, error, IRQ, sample tick, three refusal bits, 32-bit read data and two signed 16-bit outputs return to the machine. The private sample port sends valid, write, a 19-bit word index and 32-bit data. It accepts grant, reply, other and 32-bit read data. The RAM controller owns the memory clock slots. A reply during guest pause is saved once. Synchronous guest reset clears pending transactions. Both audio clocks must observe reset.

The [port inventory](../../fpga/mister/compact-ports.md) lists each elaborated name, direction, width and total. It includes both sides of each wrapper. See the port declarations under `fpga/*/compact/` for clock and reset wiring. The bus test checks the ordinary address path. The compact smoke test drives real downloads, checks all output pixels for one frame and exercises the boot path with a simulated mounted disk.

## Consequences

A supported V2 version alone cannot imply hardware scenes, a glyph plane or timed PCM streaming. The first boot target is the shell. Desktop use still needs a raster text and cursor path. Simulation, placement, timing closure and operation on a physical board are separate results.
