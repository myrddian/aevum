<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CONS-32 sound

For compact V2, use the [GUS and programmable synth](synth/README.md#compact-board).
It combines 4 MiB of sample memory and twelve PCM voices with the revision 2 DSP or its eight-voice
factory instrument. The older implementation below remains a test reference.

## Original sound device

The guest programs eight sample channels and eight synthesizer voices at
`0xF005B000`. Both groups share the stereo mixer and integer state-variable
filter. Sample-end events feed bit 5 of the interrupt controller. Register
writes take effect before the device tick on that guest edge, as in
[the C device](../../hardware/devices/sound_output.c).

## Timing and storage

The 16 MHz device clock generates 441 sample ticks per 160,000 advancing
guest clocks. On a tick the device captures the oscillator and sample-channel
inputs, advances the guest-visible positions and envelopes, and latches IRQs.
A single multiplier processes the captured frame. MiSTer receives the signed
16-bit stereo pair one sample period later, approximately 22.68 µs. The DAC
can publish the last captured frame even after CPU HALT.

All eight sample channels share one PCM stepper. The channel table holds
each active and staged segment and its predicted next position, fraction
and end action. A frame makes all eight predictions visible together. An
accepted channel write on that edge uses the edited channel for both the
sample and the prediction. A position or control read on the following CPU
edge sees the consumed prediction even if the scanner has yet to visit
that channel.

The guest has one access slot per 16 MHz clock. A second slot on the
existing 128 MHz clock lets the stepper prepare one channel for the next
frame. The eight-slot scan completes even during uninterrupted guest
writes. The parallel frame outputs hold the sample address, mixer controls
and end IRQ for each channel.

The 128 MHz SDRAM controller clears an additional 2 MiB above the 16 MiB of
guest main RAM at power-up. Warm reset preserves both regions. The sample
aperture exposes a word cursor, a word data port with auto-increment, and
wraparound at 2 MiB. The CPU can read a pending store on its access edge.
On a frame tick, the sample reader records the write-queue boundary. It drains
earlier writes before fetching the frame and holds later writes until the
fetches finish. This preserves the sample seen by the mixer when software
rewrites an address during playback.

The CPU sound MMIO path has no wait state. A cursor write requests the first
word during the address-write cycle. When its slot permits two reads, the
controller fetches the next consecutive word as well. At a 2 KiB stripe
boundary, it opens the row on the other SDRAM chip one fast clock later.
The same address calculation handles the 2 MiB wrap. Short slots use a
single burst. Simulation checks each required read, queue capacity, sample
deadlines and the refresh interval of each SDRAM chip.

## Verification

Run `sh fpga/test/sound-test.sh` for the reduced-memory regression. Run
`sh fpga/test/sound-test.sh full` to exercise all 2 MiB of address range,
including the last word and wrap to zero. Both tests compare each guest bus
reply, IRQ, sample tick and delayed stereo sample to the repository's C
implementation. The RAM and SDRAM pin models run on the same simulated clocks
as the integrated core.

The MiSTer machine test also loads [sound-demo.uasm](../test/sound-demo.uasm)
through the download port. The C CPU and the RTL CPU run the same payload.
It writes and reads the sample data port, programs a centre-panned sawtooth
and enters a microcode loop. The test compares the bus, CPU phase, A2 and
both signed audio outputs on each of 12,000 CPU edges.

## Reference systems and integration boundary

The voice organization follows the MiSTer C64 SID example of separate
oscillator, envelope and filter logic. The sample lanes use Paula's
period/reload structure as a reference. CONS-32 defines its own frequency,
loop, filter and arithmetic rules. The RTL is project-authored.
[MiSTer C64 SID](https://github.com/MiSTer-devel/C64_MiSTer/blob/c0c4a9266c62b6fbd64baaae1f97cc007da2cff5/rtl/sid/sid_top.sv)
and [Minimig Paula](https://github.com/MiSTer-devel/Minimig-AGA_MiSTer/blob/6488549b9d416e9ad18f5b485455cb59d1c94319/rtl/paula_audio_channel.v).

For a size comparison, Quartus Prime Lite 23.1std.1 build 993 fitted the
pinned audio blocks alone on the same 5CSEBA6U23I7. Clocks were constrained
to 16 MHz, with virtual data pins and default HDL parameters.

| Reference block | Channels in the fit | ALMs | M10Ks | DSPs |
| --- | --- | ---: | ---: | ---: |
| C64 `sid_top`, dual SID and multiple filters enabled | 6 synth voices | 2,417 | 26 | 7 |
| Minimig `paula_audio`, including its mixer | 4 sample channels | 375 | 0 | 4 |
| ao486 Gravis UltraSound `gf1` | Up to 32 PCM voices | 1,141 | 8 | 1 |
| Saturn `SCSP`, including effects DSP | 32 PCM/FM slots | 2,477 | 24 | 5 |
| PlayStation `spu`, including sample caches and reverb | 24 ADPCM voices | 5,616 | 82 | 13 |
| CONS-32 `cons32_sound` before stepper sharing, sample words supplied at its ports | 8 PCM and 8 synth voices | 7,963 | 0 | 1 |
| CONS-32 `cons32_sound` with the shared PCM stepper | 8 PCM and 8 synth voices | 4,032 | 0 | 1 |

The PlayStation fit also constrained its double-rate clock to 32 MHz. The
shared CONS-32 engine uses the 128 MHz memory clock alongside the 16 MHz guest clock.
These standalone fits measure area. Each leaves external sample memory and
its physical controller outside the fit. The standalone CONS-32 figure
excludes `cons32_sound_memory`. Quartus can pack the engine differently
when it fits the whole machine.

The GF1 stores state in two 32-entry tables and walks the active voices.
Saturn carries a slot number through shared processing stages. The
PlayStation duplicates its voice register RAM so the CPU and the renderer
have independent read ports and both copies see each write.
[GF1 voice tables](https://github.com/MiSTer-devel/ao486_MiSTer/blob/3f9d5095426c75abe9d0a0b9609b0d45c1d148c8/rtl/soc/gus/gf1.v#L2657-L2672),
[SCSP slot pipeline](https://github.com/MiSTer-devel/Saturn_MiSTer/blob/964714a0655ca10321c735da2dfb7d828d9966e0/rtl/Saturn/SCSP/SCSP.sv#L285-L329),
[SPU register ports](https://github.com/MiSTer-devel/PSX_MiSTer/blob/94c0dec69e6c062b0790851d1ea0e68974f80726/rtl/spu.vhd#L596-L625).

The Paula fit receives sample words from its DMA interface. The CONS-32
machine also owns the private sample-memory port, fractional positions,
staged segments and the ordering of CPU writes against frame reads.

Guest MMIO drives channel playback and synthesis in this image. The
four-channel list executor will supply sequencer PCM ingress and timed sample
batches. Its mixer input is currently tied to silence.
