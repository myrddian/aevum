<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Sound

The ÆVUM 32 sound device plays sampled audio and synthesized instruments and mixes them into one 44.1 kHz stereo stream. It has two engines. A GUS-style PCM engine (named after the Gravis UltraSound card it resembles) plays twelve sample voices from a private 4 MiB sample store. A programmable synth DSP (digital signal processor) runs either a built-in eight-voice factory instrument or one instrument program loaded by the guest. A shared mixer adds both engines, sends selected voices through a state-variable filter, applies master volume and drives the board's audio output. The CPU controls everything through memory-mapped I/O (MMIO) at `F005B000`, and the device raises IRQ 5 for sample events.

![Block diagram of the sound device: the CPU writes MMIO words to the sound endpoint; a cursor and data port in the GUS PCM engine fill a private 4 MiB sample store in SDRAM through its own memory port; the 64 MHz synth DSP runs the factory or a guest instrument; PCM and DSP sums meet in the stereo mixer, pass the filter and master volume and reach the MiSTer audio output; end and ramp events raise IRQ 5](../diagrams/sound.svg)

This page describes the V2 board contract, which the default emulator also implements. See [Private sample store and PCM voices](../decisions.md#private-sample-store-and-pcm-voices) and [Programmable synthesizer](../decisions.md#programmable-synthesizer) for why the device is shaped this way.

## Structure

| Part | What it does | Size |
|---|---|---|
| MMIO endpoint | Decodes the 4 KiB sound window, stages DSP and factory accesses, answers the DSP probe | `F005B000–F005BFFF`, aligned 32-bit words only |
| Sample store | Holds PCM sample data. Only the sound device can address it | 4 MiB (4,194,304 bytes) |
| GUS PCM engine | Twelve voices with loops, queued segment swaps, volume ramps, pan and interpolation. Generates the 44.1 kHz tick | 12 voices |
| Synth DSP | Factory instrument or one guest program, with its own multipliers, wave tables and delay ring | 8 factory voices, or up to 1,280 instruction issues per tick |
| Mixer | Adds PCM and DSP contributions once per tick, routes each source dry or to the filter | 22-bit signed internal sums |
| Filter | One integer state-variable filter (SVF) shared by all routed sources | Low, band and high pass, any combination |
| Master | Left and right gain, then saturation to signed 16 bits | 0–255 per side |

The sample store is a 4 MiB region of the board's SDRAM, placed directly above the 32 MiB of guest RAM at SDRAM offsets `02000000`–`023FFFFF`. It is not in the CPU's address space. The CPU reaches it only through the sound device's cursor and data port, and the PCM engine reaches it through a private SDRAM port with one transaction in flight. The CPU's RAM traffic never shares a queue with sample fetches, so CPU timing does not depend on how many voices are playing.

The synth DSP has no memory port at all. It cannot read the sample store, CPU RAM or video memory, and it has no audio input except the dry mix of its own voices. A faulty program can silence the synth but cannot block or alter PCM playback.

## Clocks and timing

| Clock | Rate | Drives |
|---|---|---|
| CPU and CSC bus | 32 MHz | MMIO endpoint, GUS PCM engine, mixer, tick generator |
| Synth DSP | 64 MHz | DSP pipeline, factory scan, scheduler |
| SDRAM controller | 96 MHz | Sample store reads and writes |
| Sample tick | 44.1 kHz | Voice stepping, DSP frames, mixer output |

The CSC is the central service controller, the block that decodes the bus and owns RAM on the board. The tick comes from a phase accumulator on the 32 MHz clock: it adds 441 each clock and emits a tick when it passes 319,559, so 320,000 CPU clocks give exactly 441 ticks. Ticks are 725 or 726 CPU clocks apart, which is 1,450 or 1,452 DSP clocks. The tick, the synth and sample fetches keep running during bus and graphics stalls. The reference emulator times the CPU at 16 MHz and derives the same 44.1 kHz rate from its own accumulator.

Latency is fixed. On each tick the PCM engine scans its twelve voices and the mixer adds the DSP sums that were captured on that tick. The result is published to the audio output on the next tick. The DSP computes frame N between ticks N and N+1, so a synth change reaches the output one tick later than a PCM change.

Most sound registers complete in one bus cycle. Factory voice registers, DSP registers and RAMP_STATUS take three CPU cycles, because the request crosses into the 64 MHz DSP and back. See the [compact board adapter](../../spec/devices/synth-dsp-v2.md#compact-board-adapter) for the exact edges.

## Register map

All offsets are hexadecimal from `F005B000`. Use aligned 32-bit accesses. Include [`aevum.h`](../../compiler/runtime/include/aevum.h) for the global registers, [`aevum_compact.h`](../../compiler/runtime/include/aevum_compact.h) for the twelve PCM voices and [`aevum_dsp.h`](../../compiler/runtime/include/aevum_dsp.h) for the DSP port.

| Offset | Name | Access | Meaning |
|---|---|---|---|
| `000` | SRAM_ADDR | R/W | Sample cursor: word-aligned byte offset in the 4 MiB store, `000000`–`3FFFFC` |
| `004` | SRAM_DATA | R/W | Little-endian word at the cursor. Each completed access advances the cursor by 4, wrapping to zero after `3FFFFC` |
| `008` | MASTER_VOLUME | R/W | Left gain in bits 7–0, right in bits 15–8. Resets to `FFFF` |
| `00C` | STATUS | R/W1C | Sticky end bits, one per voice (bits 11–0), for voices with end IRQ enabled. Write ones to clear |
| `010` | FILTER_CUTOFF | R/W | 0–2047 |
| `014` | FILTER_RESONANCE | R/W | 0–15 |
| `018` | FILTER_MODE | R/W | Bit 0 low pass, bit 1 band pass, bit 2 high pass. Zero bypasses the filter output |
| `01C` | RAMP_STATUS | R/W1C | Sticky ramp bits 11–0. Also carries the DSP probe signature in its upper bits |
| `100 + 40n` | PCM voice n | | n = 0–11, 64 bytes each, table below |
| `400 + 40n` | Factory voice n | | n = 0–7, the factory instrument |
| `600–62C` | DSP port | | ID, command, status and program upload |

### PCM voice registers

Pointers count sample points, not bytes. For 16-bit samples divide the byte address by two. The last valid point is `3FFFFF` (4,194,303) for 8-bit data and `1FFFFF` (2,097,151) for 16-bit data. END is inclusive.

| Offset | Register | Meaning |
|---|---|---|
| `00, 04, 08` | START, END, CURRENT | Loop start, inclusive end and absolute play position. CURRENT may begin before START as a lead-in |
| `10` | RATE | 16.16 fixed-point points per output sample, up to 8.0 (`80000`) |
| `14, 18` | VOLUME, PAN | 0–255 each. Pan 0 is full left |
| `1C` | CONTROL | Bit 0 play, 1 16-bit, 2 end IRQ, 3 route to filter, 4 interpolate, 5 ping-pong, 6 loop |
| `20` | POSITION | Read the current point |
| `24, 28, 2C` | RAMP, RAMP_CONTROL, PHASE | Volume ramp, its control, and the fractional phase with the reverse flag in bit 16 |
| `30, 34, 38, 3C` | NEXT_START, NEXT_END, NEXT_CURRENT, SWAP | A queued replacement segment and when to take it |

The [V2 board contract](../../spec/devices/mister-compact-v2.md#sound) gives every bit and edge case.

## Programming model

Sound is a claimed device. In the kernel a task takes ownership with `SoundAcquire`, and LIBSND does this for you in `snd_init`. A program in user mode has no mapping for the sound page: each access faults, and the kernel's sound driver performs it while the program holds the claim ([kernel v17](../../spec/abi/kernel-v17.md)). The claim covers the PCM voices and the synth together. The kernel releases it when the owning task exits, is killed or traps, and it stops playback and disables the filter on the way out. Sample data stays in the store.

There are two ways to drive the device. [LIBSND](../../spec/abi/libsnd-v1.md) is the normal one: it allocates sample memory, keeps an eight-channel allocation policy, plays MOD music and schedules timed effects on the CPU. Direct MMIO through `aevum_compact.h` gives a program all twelve voices and every register.

### Load samples

The CPU fills the sample store through the cursor and data port.

1. Write the word-aligned byte address to SRAM_ADDR (`F005B000`).
2. Write 32-bit little-endian words to SRAM_DATA (`F005B004`). Each completed write stores one word and advances the cursor by four bytes.
3. Reads from SRAM_DATA work the same way, so software can verify an upload.

Samples are signed 8-bit or signed 16-bit little-endian. A long upload is fastest with the `OUTW` block store, which writes many words to one port address in a single microcoded instruction (see [Microcoded block operations](../decisions.md#microcoded-block-operations)). LIBSND's `snd_sample_upload` does exactly this in batches of 32 words with interrupts briefly disabled, so no other code moves the cursor mid-batch. `snd_sample_begin`, `snd_sample_write` and `snd_sample_commit` split a large sample across several calls. LIBSND refuses a sample that does not fit in the free part of the 4 MiB store.

### Start a voice

To play a sample on voice n directly:

1. Stop the voice by writing 0 to CONTROL. Pointers may only change while the voice is stopped.
2. Write START, END and CURRENT as point indices. A looping sample needs at least eight points between START and END.
3. Write RATE. `10000` plays one point per output sample, so a sample recorded at 22,050 Hz plays at its own pitch with RATE `8000`. LIBSND's `snd_sample_rate_hz` and `snd_sample_rate_note` compute this value.
4. Write VOLUME and PAN.
5. Write CONTROL with play (bit 0) plus any of 16-bit, end IRQ, filter, interpolation, ping-pong and loop.

PLAY clears the fraction and the direction. STOP keeps the current point, so a later PLAY without new pointers resumes. Without the loop bit a voice stops at END. With loop it jumps back to START, or reverses direction when ping-pong is also set. Interpolation blends each point with its neighbour using the 16-bit fraction.

**Queued segments.** To change sample without a click, write NEXT_START, NEXT_END and NEXT_CURRENT, then write SWAP. SWAP selects disarm (0), play once (1), loop (2) or silence (3) at the next END boundary. The replacement uses the voice's current sample width. Disarm before editing a queued segment. Any CONTROL write cancels a pending swap. LIBSND uses this to change MOD instruments on the beat.

**Volume ramps.** RAMP holds four bytes, from low to high: lower volume, upper volume, step and divider. RAMP_CONTROL bits 0–4 enable the ramp, choose downward travel, repeat, bounce at the limits of a repeating ramp, and request an interrupt. A ramp needs lower < upper and a nonzero step. The volume starts at the opposite limit and moves one step every divider + 1 ticks. Writing VOLUME or RAMP stops the ramp.

### Interrupts

The device has one interrupt line, IRQ 5 on the [interrupt controller](../decisions.md#interrupt-controller). It is raised when a voice with the end-IRQ bit (CONTROL bit 2) reaches its END boundary, or a ramp with its IRQ bit reaches a limit. The same events set the voice's bit in STATUS (`00C`) or RAMP_STATUS (`01C`). The handler reads those registers to see which voices fired and writes ones back to clear them. The bits are sticky, so software that leaves IRQ 5 disabled at the controller can poll them instead. A voice without the end-IRQ bit sets no STATUS bit.

### Load and play a synth program

At power-up the DSP runs the factory instrument: eight oscillator voices with triangle, saw, pulse and noise waveforms, sync, ring modulation and ADSR envelopes, programmed through the registers at `400 + 40n`. LIBSND reaches them through `snd_voice_start` and the effect and clip calls.

A guest instrument replaces the factory voices while it runs. Instruments are written in the DSP's own assembly language and built with the `aevum-dsp` tool, which assembles, checks, disassembles and profiles images:

```sh
make build/aevum-dsp
build/aevum-dsp asm toolchain/dsp/examples/echo.asm -o build/ECHO.DSP
build/aevum-dsp profile build/ECHO.DSP --schedule
```

A revision 2 image is 35,872 bytes: a 32-byte header, 512 instruction words, 256 parameter defaults and 8,192 16-bit wave-table entries, protected by a CRC. From a program, use LIBSND:

| Call | Effect |
|---|---|
| `snd_dsp_validate(file, bytes)` | Checks the whole image, including CRC, schedule and instruction legality. Needs no hardware |
| `snd_dsp_load(file, bytes)` | Validates, then uploads a silent image |
| `snd_dsp_play(patch_id, generation)` | Starts the installed program with its default parameters |
| `snd_dsp_apply(edits, count)` | Sends 1–32 parameter edits that take effect together on one tick |
| `snd_dsp_stop()` / `snd_dsp_drop()` | Silences the program and returns to the factory instrument, keeping or forgetting the image |

From the shell, `DSP INFO`, `DSP LOAD /SYS/SOUND/TONE.DSP`, `DSP PLAY` and `DSP DROP` do the same. Underneath, the load is a short command sequence on the DSP port: `STOP`, `BEGIN`, write SHAPE and PATCH_ID, stream the image words to IMAGE (`614`), `COMMIT`, then `RUN`. BEGIN and DROP complete at once; the other commands complete on a later tick. Software polls the completion counter in STATUS bits 31–16 and the state in bits 2–0 (factory, stopped, loading, priming, running, faulted). `RESTORE` returns to the factory instrument and `QUIET` silences everything from any state. The [revision 1 device spec](../../spec/devices/synth-dsp-v1.md#discovery-and-bus-contract) lists every register and command, and the [revision 2 spec](../../spec/devices/synth-dsp-v2.md) the extensions.

In a protected program every single store to a device traps to the kernel, so LIBSND sends the image words and each batch of parameter edits with one `OUTW`. The kernel moves up to 4,096 words of it in one trap.

The kernel probes for the DSP once at boot by writing two key words to RAMP_STATUS and reading the signature back, then reading the ID at `600` (`44535002` for revision 2). `SoundDspVersion` reports the result.

## The synth DSP

The DSP is a fixed-schedule processor in the style of the Analog Devices SigmaDSP and Spin FV-1 audio chips. It has no jumps and no waits. Every tick it runs the same straight-line program, in three sections:

| Section | Runs | Typical use |
|---|---|---|
| Control | Once per tick | LFOs, shared modulation values published to the voices |
| Voices | Once per voice, V times | Oscillators, envelopes, per-voice filters |
| Effects (FX) | Once per tick | Delay, echo and stereo processing on the dry voice mix |

The SHAPE word declares the voice count V and the section lengths. The image is refused unless the voice body L, control length C and effects length F satisfy L + C + F ≤ 512 instructions and V × L + C + F + 8 per nonempty global section ≤ 1,280 issues. That issue budget is what fits in one 44.1 kHz period at 64 MHz once parameter transfer, drain and guard time are set aside. The COST register reports the issues actually used, and a frame that misses its deadline faults instead of stalling.

Four interleaved contexts hide the pipeline latency: issue i uses context i modulo 4, so a dependent instruction sits four slots later. The datapath is 24-bit.

| Resource | Size | Used by |
|---|---|---|
| Wide multiplier | Signed 24 × 24, 56-bit saturating accumulator | Guest arithmetic and wave-table interpolation |
| Factory scaler | Signed 16 × unsigned 8 | Factory voice gain only, so factory timing is independent of guest code |
| Wave tables | 16 banks × 512 signed 16-bit entries | `WAVE` interpolated lookups |
| Delay ring | 32,768 signed 16-bit words (64 KiB) | `DREAD` and `DWRITE` in the FX section. Up to 16,384 stereo frames, about 370 ms |
| Parameters | 256 words | Defaults from the image, live edits through PARAM and APPLY |
| Lane memory | 16 persistent words per lane in control and FX | `LOAD` and `STORE` |

The factory instrument scans its eight voices in 56 DSP clocks with one shared envelope calculation. It uses the separate small scaler so that its output never waits for the wide multiplier.

Each frame produces three signed sums, each clamped to 21 bits: dry left, dry right and a mono filter send. The mixer adds them after the PCM scan. A fault or a missed deadline zeroes the synth contribution and enters the FAULTED state. PCM, filter and master keep running. The FAULT register records the reason, program counter and voice.

## Mixer, filter and output

On each tick the mixer combines every source the same way. A PCM voice contributes `s = (sample × VOLUME) >> 8`. A dry source adds `(s × (255 − PAN)) >> 8` to the left sum and `(s × PAN) >> 8` to the right. A source with its filter bit set adds `s` to the filter input instead. The DSP sums join the dry left, dry right and filter input directly.

The filter is an integer state-variable filter. FILTER_CUTOFF sets its frequency coefficient (`64 + 32 × cutoff`) and FILTER_RESONANCE its damping. FILTER_MODE selects which of the low, band and high outputs to sum. The filtered signal is clamped to 16 bits and added equally to both sides. Each side is then multiplied by its master gain, shifted right by 8 and saturated to signed 16 bits. The [mixer formulas](../../spec/devices/mmio-v3.md#frame-clock-mixer-and-output) are exact.

On the board the result drives the MiSTer framework's `AUDIO_L` and `AUDIO_R` as signed 16-bit samples. In the emulator the same samples go to the host through SDL.

## Two implementations

The C17 reference model and the RTL implement the same device, and the tests compare them sample for sample.

| | C17 model | RTL |
|---|---|---|
| PCM voices | `hardware/devices/sound_compact.c` | `fpga/sound/compact/gus12.sv` |
| Mixer and filter | `sound_output.c`, `sound_filter.c` | `gus_mix.sv` |
| Synth DSP | `sound_dsp_bus.c`, `sound_dsp_frame.c`, `sound_dsp_isa.c` | `fpga/sound/synth/` |
| MMIO endpoint | `sound_bus.c` | `aevum_audio_endpoint.sv` |
| Sample memory | Private state in the machine image | `gus_port.sv` into the SDRAM controller |

The Odin simulator and desktop run the C model and play its output (see [C owns hardware, Odin owns the host](../decisions.md#c-owns-hardware-odin-owns-the-host)). Sound state, including the sample store and DSP state, is part of every snapshot.

The C model also contains a reference profile with eight length-based sample channels, a 2 MiB sample RAM and timed sample batches, where the list engine writes voice registers at exact sample ticks. The board has none of these. It advertises "no timed PCM service" in SYSTEM_FEATURES, and LIBSND schedules MOD effects on the CPU instead.

## Limits

- 4 MiB of sample memory in total. LIBSND rejects a sample that does not fit in one free extent.
- Twelve PCM voices. LIBSND uses eight of them through its allocation policy; direct MMIO can use all twelve.
- One sample width per voice segment. A queued replacement inherits the active width.
- Rate up to 8 points per output sample. Faster sources must be resampled in software.
- One guest synth program at a time, and it excludes the factory voices while it runs.
- 512 instructions and 1,280 issues per tick. The DSP has no branches, loops or memory access.
- One shared filter for all routed sources.
- PCM output has one tick of latency and synth output two.
- No audio input, and no private DMA path into the sample store. It fills only through the data port, from the CPU or from a kernel sequencer job whose COPY targets the port.

## Where it lives

| What | Path |
|---|---|
| Board contract (sound section) | [spec/devices/mister-compact-v2.md](../../spec/devices/mister-compact-v2.md#sound) |
| Synth DSP revision 2 | [spec/devices/synth-dsp-v2.md](../../spec/devices/synth-dsp-v2.md) |
| Synth DSP device, ISA and image ABI (revision 1 base) | [spec/devices/synth-dsp-v1.md](../../spec/devices/synth-dsp-v1.md), [spec/isa/synth-dsp-v1.md](../../spec/isa/synth-dsp-v1.md), [spec/abi/synth-dsp-v1.md](../../spec/abi/synth-dsp-v1.md) |
| Mixer and filter formulas | [spec/devices/mmio-v3.md](../../spec/devices/mmio-v3.md#frame-clock-mixer-and-output) |
| LIBSND ABI | [spec/abi/libsnd-v1.md](../../spec/abi/libsnd-v1.md) |
| C model | [hardware/devices/](../../hardware/devices/) (`sound_*.c`, `sound_dsp*.c`), [hardware/cpu/list_sample.c](../../hardware/cpu/list_sample.c) |
| RTL: PCM engine, mixer, endpoint | [fpga/sound/compact/](../../fpga/sound/compact/) |
| RTL: synth DSP | [fpga/sound/synth/](../../fpga/sound/synth/) |
| RTL: board wiring and sample SDRAM port | [fpga/io/compact/aevum_csc_media.sv](../../fpga/io/compact/aevum_csc_media.sv), [fpga/memory/compact/aevum_psx_port.sv](../../fpga/memory/compact/aevum_psx_port.sv) |
| Host audio | [simulator/desktop/audio.odin](../../simulator/desktop/audio.odin), [simulator/monitor/audio.odin](../../simulator/monitor/audio.odin) |
| Guest headers | [aevum.h](../../compiler/runtime/include/aevum.h), [aevum_compact.h](../../compiler/runtime/include/aevum_compact.h), [aevum_dsp.h](../../compiler/runtime/include/aevum_dsp.h), [aevum_snd.h](../../compiler/runtime/include/aevum_snd.h) |
| Kernel ownership and DSP probe | [kernel/sound.c](../../kernel/sound.c) |
| LIBSND and the shell `DSP` command | [system/libsnd/](../../system/libsnd/), [system/sound/dsp.HC](../../system/sound/dsp.HC) |
| DSP assembler and examples | [toolchain/dsp/](../../toolchain/dsp/) |
| Tests | [tests/dsp/](../../tests/dsp/), [tests/integration/sound/](../../tests/integration/sound/), [fpga/test/synth/](../../fpga/test/synth/), [fpga/test/compact/bus.sh](../../fpga/test/compact/bus.sh), [fpga/test/sound-test.sh](../../fpga/test/sound-test.sh) |
