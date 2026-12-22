<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# The MiSTer board build

The MiSTer core is ÆVUM 32 built as one FPGA image for the DE10-Nano board with a MiSTer SDRAM module. It packs the CPU, the central service controller (CSC), the V2 graphics engine, sound, storage and input into the Cyclone V fabric. The MiSTer framework around it provides HDMI output, audio output and the link to the board's ARM processor, which loads files and serves disk images. This page covers the board as a whole: how the core is put together, built, clocked, reset, checked and installed. The units inside it have their own pages: [CPU](cpu.md), [memory and bus](memory-and-bus.md), [graphics](graphics.md), [sound](sound.md) and [devices](devices.md).

![The Cyclone V on the DE10-Nano: the MiSTer framework, the emu wrapper and the ÆVUM 32 machine, with the SDRAM board, DDR3 through the HPS, the HDMI scaler, audio out and the HPS file, disk and input links](../diagrams/mister-board.svg)

## The board

| Part | What ÆVUM uses it for |
|---|---|
| Cyclone V SoC 5CSEBA6U23I7 | FPGA fabric: 41,910 ALMs, 553 M10K block RAMs, 112 DSP blocks |
| HPS (hard processor system), dual ARM Cortex-A9 | Runs the MiSTer menu. Sends files and disk blocks to the core over `HPS_BUS`. Owns the DDR3 controller |
| DDR3, 1 GiB, behind the HPS | 16 MiB VRAM and two XRGB8888 framebuffers, reached through the framework's FPGA-to-SDRAM bridge |
| MiSTer SDRAM board (XS-DS, 128 MiB) | Two AS4C32M16SB chips on a shared 16-bit bus. Holds the 32 MiB of main RAM, the 4 MiB sample store and the 128 KiB ROM |
| HDMI output | Driven by the MiSTer scaler from the framebuffer or from the startup console |
| Audio output | The framework's audio block sends the core's 16-bit stereo to HDMI and the I/O board outputs |
| 50 MHz board oscillator | Reference for the core PLL. Also clocks the LED synchronisers |

The HPS (hard processor system) is the ARM side of the chip. ALM (adaptive logic module) is the Cyclone V logic cell. M10K is a 10-kilobit block RAM.

## Structure of the core

The MiSTer template's `sys_top` holds the framework: `hps_io`, the HDMI scaler (`ascal`), the audio output, the DDR3 bridge (`sysmem`) and the HDMI and audio PLLs. It instantiates `emu`, which is ÆVUM's board wrapper. `emu` owns the core PLL, the cold-reset pipeline, the input adapters, the board synchronisers and the menu definition. It instantiates `cons32_machine`, the machine itself.

Inside `cons32_machine`:

- **CPU** (`cons32_csc_cpu`): the microcoded CPU with its instruction and data caches and, in the split build, the MMU (memory management unit). See [CPU](cpu.md).
- **CSC** (`cons32_csc`): physical address decode, the shared 8 KiB write-through RAM cache, the two DMA list engines and four peripheral slots. Every CPU reply is registered. See [memory and bus](memory-and-bus.md) and [the CSC serves the bus](../decisions.md#the-csc-serves-the-bus-owner).
- **Loaders**: `cons32_download` writes microcode into the CPU's control store. Two `cons32_native_loader` instances write the native image into RAM and the ROM image into the ROM region of SDRAM.
- **Slot 0, graphics** (`cons32_csc_graphics`): the V2 engine with its command processor (CP), pixel processor (PP), blitter, Copper, scanout and DDR3 bridge. See [graphics](graphics.md).
- **Slot 1, sound** (`cons32_csc_sound`): twelve PCM voices and the programmable synthesizer. See [sound](sound.md).
- **Slot 2, storage** (`cons32_csc_disk`): the block medium page, with the I/O adapter, the v9 alias and their shared 512-byte buffer, over ten `hps_io` disk slots. See [devices](devices.md#the-io-adapter).
- **Slot 3, system** (`cons32_csc_system`): timers, the 64-bit machine timebase, the input event FIFO, the interrupt controller and the startup text console. The timebase reaches the CPU over its own 64-bit TIME link. See [devices](devices.md).
- **SDRAM port** (`cons32_psx_port` and `cons32_psx96`): one ordered request slot to the SDRAM controller, plus a separate port for PCM sample reads.

### Physical memory on the board

| Region | Size | Where it lives |
|---|---|---|
| Main RAM | 32 MiB (`RAM_BITS` 25) | SDRAM, `00000000`–`01FFFFFF` |
| Sample store | 4 MiB (`SOUND_BITS` 22) | SDRAM, `02000000`–`023FFFFF`, after main RAM. Reached only through the sound device |
| ROM | 128 KiB (`ROM_BITS` 17) | SDRAM, `02400000`–`0241FFFF`, after the sample store. Seen by the CPU at `FFFE0000` |
| VRAM | 16 MiB | DDR3. Not mapped for the CPU |
| Framebuffers | Two XRGB8888 buffers | DDR3. Written by scanout, read by the scaler |

The three regions need 36.125 MiB, so the core needs the dual-chip SDRAM board: a 32 MiB module is too small. A 16 MiB RTL profile (`RAM_BITS` 24) remains for simulation. On a cold start the SDRAM port clears all three SDRAM regions before it reports ready. The guest-visible map is in [memory and bus](memory-and-bus.md) and [spec/devices/mister-compact-v2.md](../../spec/devices/mister-compact-v2.md).

## The build profile

One board profile is supported: **compact V2**, the hardware contract in [mister-compact-v2](../../spec/devices/mister-compact-v2.md). V2 is the only graphics hardware ([decision](../decisions.md#v2-is-the-only-graphics-hardware-owner)). The build script still builds an older non-V2 board without `-CompactV2`, but that image has no V2 graphics and is not a target.

The profile is chosen at build time with switches to [build.ps1](../../fpga/mister/build.ps1):

| Switch | Effect |
|---|---|
| `-CompactV2` | Selects the compact V2 board. Required for everything below |
| `-SplitNative` | Builds the split CPU: the native pipeline, write-back caches and MMU. Sets the `CONS32_SPLIT_NATIVE` macro. This is the current board CPU |
| `-PpGroups 8` or `12` | Number of PP execution groups. 8 is the default and sets `PP_EIGHT`. Both sizes give software the same interface ([decision](../decisions.md#four-lane-pp64)) |
| `-PlacementSeed N` | Changes only the Quartus placement seed. Compare seeds with everything else fixed |
| `-FastFit` | Uses the Quartus fast fitter. The standard fitter is the default |

The current board build is

```powershell
./fpga/mister/build.ps1 -Template <Template_MiSTer checkout> -Build <fresh directory> `
    -Quartus <path to quartus_sh> -CompactV2 -SplitNative -PpGroups 8 -PlacementSeed 8
```

The split CPU needs the matching MMU microcode, `build/native-stack-v6-mmu.c32u`, which the default system runs in protected user mode. Do not load it on a build without `-SplitNative`.

## Building the core

You need PowerShell, Git, tar, Python 3 on `PATH`, Quartus Prime Lite 23.1std for Cyclone V, and a local checkout of the [MiSTer template](https://github.com/MiSTer-devel/Template_MiSTer). Build the boot font first with `make build/font8x16.bin`. [fpga/mister/README.md](../../fpga/mister/README.md) has the full command reference.

`build.ps1` does the following, in order:

1. Exports the pinned template revision `d6324f23` (`sys/`, the PLL files and `Template.qsf`) into a fresh build directory. The source checkout is never changed.
2. Writes `CONS32.qsf` from `Template.qsf`. For compact V2 it turns on the MiSTer framebuffer (`MISTER_FB=1`), turns off register retiming to keep the CP's registered issue boundary, adds the profile macros and sets the seed.
3. Runs [compact.py](../../fpga/mister/compact.py), which stages the compact source set into `core/` and `gfx/`, copies [cons32.sdc](../../fpga/mister/cons32.sdc) and [files.qip](../../fpga/mister/files.qip), writes the boot font as `boot_font.hex`, and calls [board_scaler.py](../../fpga/mister/board_scaler.py). That script checks the build copy of the scaler against a pinned SHA-256 and splits its arithmetic across extra pipeline stages without changing pixel latency ([decision](../decisions.md#board-synchronisers-and-the-scaler)).
4. Compiles `output_files/CONS32.rbf` with Quartus.
5. Runs the board checks: the pin audit ([check-board-pins.tcl](../../fpga/mister/check-board-pins.tcl)), the timing endpoint report ([report-violations.tcl](../../fpga/mister/report-violations.tcl) and [violations.py](../../fpga/mister/violations.py)), the audio paths ([report-audio.tcl](../../fpga/mister/report-audio.tcl)), device isolation ([report-isolation.tcl](../../fpga/mister/report-isolation.tcl)) and the SDRAM pins ([report-sdram.tcl](../../fpga/mister/report-sdram.tcl)).

The script keeps the RBF but exits nonzero if any check fails. A generated RBF alone does not show that timing closed. Read `output_files/violation-groups.tsv`, `isolation.tsv`, `audio-paths.tsv`, `sdram-pins.tsv` and `sdram-paths.rpt` before putting an image on a board.

The guest files come from the ordinary Makefile:

```sh
make CC=clang split-images
make build/native-stack-v6-mmu.c32u build/kernel.c32n build/shell.img build/system.img
```

`split-images` builds the files of the automatic disk boot: the native disk loader `boot0.rom`, the MMU microcode `boot1.rom`, `boot0.vhd` holding `/KERNEL`, the system disk `system0.vhd` and an empty user disk `user0.vhd`. The second line builds the files for loading the kernel by hand.

There is no Makefile target for the FPGA image itself. The RTL simulations under `fpga/test/compact/` need Verilator 5 and are run by hand (see [Checks](#checks)).

## Resources and fit

These are the figures for the current board build: the split CPU with 32 MiB of RAM and 4 MiB of PCM, 8 PP groups and placement seed 8 ([record](../../fpga/mister/README.md#32-mib-ram-and-4-mib-pcm-board-check)). Quartus Prime 23.1, standard fit.

| Resource | Used | Of | Share |
|---|---:|---:|---:|
| ALMs | 38,704 | 41,910 | 92% |
| Registers | 35,079 | | |
| M10K block RAMs | 502 | 553 | 91% |
| DSP blocks | 68 | 112 | 61% |
| Board pins | 145 | | all pass the pin audit |

The worst setup slack is +0.043 ns and the worst hold slack +0.070 ns. The pin, SDRAM and audio checks pass. Timing closes only for some placement seeds: of five seeds tried for the adapter core, only seed 8 met timing ([evidence](../GAPS.md#hardware-evidence-and-remaining-audit-findings)). Any addition needs a complete fit before it is accepted ([decision](../decisions.md#every-boundary-is-registered)).

## Clocking

One PLL, `mem_pll` in [emu.sv](../../fpga/mister/compact/emu.sv), makes every core clock from the 50 MHz reference. It runs in fractional mode so that 96 MHz and 25.6 MHz share one VCO. Because all outputs come from one PLL, the timing analyser treats them as related clocks and times every path between them. The CPU clock is a PLL output, never a divided register ([decision](../decisions.md#clocking-from-the-pll)).

![Core PLL outputs and clock domains, with the registered crossings between related clocks and the synchronisers at the asynchronous edges](../diagrams/mister-clocks.svg)

| PLL output | Frequency | Name in `emu` | Drives |
|---|---:|---|---|
| 0 | 96 MHz | `mem_clk` | SDRAM controller and the memory side of the PCM port |
| 1 | 25.6 MHz | `video_clk` | Startup text console video (`CLK_VIDEO`, 640 × 480) |
| 2 | 64 MHz | `gfx_clk` | V2 graphics, the DDR3 port (`DDRAM_CLK`) and the synthesizer DSP |
| 3 | 32 MHz | `cpu_clk` | CPU, CSC, loaders, peripheral slots (including the PCM voices and mixer), the machine timebase, input adapters and `hps_io` |
| 4 | 96 MHz, +1302 ps | `clk_pin` | Forwarded SDRAM clock only, through an inverting DDR output register |

The reference emulator times the CPU at 16 MHz. The board runs it at 32 MHz ([decision](../decisions.md#clock-and-approved-cpu-upgrades-owner)). Guest time stays at 16 MHz: the system slot's timebase and both timers step on every second CPU clock while the guest runs.

### The SDRAM pin clock

`clk_pin` is the 96 MHz clock shifted by 1302 ps (eight VCO phase steps). An `altddio_out` register in [cons32_psx96.sv](../../fpga/memory/compact/cons32_psx96.sv) drives `SDRAM_CLK` with the inverse of it, so the chips sample commands on the inverted, shifted edge. The 16 DQ input registers sample on `mem_clk`. Read data launched on one pin clock edge is captured on the second controller edge after it. [cons32.sdc](../../fpga/mister/cons32.sdc) states this with a two-cycle multicycle path and checks hold against the earlier edge.

The SDC assumes 0–0.75 ns one-way board flight for each path. These are design assumptions, not board measurements.

| Path | Constraint |
|---|---|
| SDRAM to FPGA DQ | input delay 2.50 ns minimum, 7.50 ns maximum, two-cycle setup |
| FPGA to SDRAM address, bank, command and write DQ | output delay −1.55 ns minimum, 2.25 ns maximum |
| Chip select, both chips | output delay −1.55 ns minimum, 7.25 ns maximum, two-cycle setup |

On a cold start the SDRAM PHY writes a marker pair to each chip and reads it back. It then picks, per chip, which input sample holds the first beat. This corrects a whole-beat shift. It cannot correct skew between bits. See [SDRAM controller](../decisions.md#sdram-controller).

### Crossings between related clocks

These crossings are timed paths. They are registered on both sides and need no synchroniser ([decision](../decisions.md#every-boundary-is-registered)).

| From | To | How |
|---|---|---|
| CPU 32 MHz | Graphics 64 MHz | [cons32_video_port.sv](../../fpga/graphic/compact/cons32_video_port.sv). Two graphics ticks per CPU tick. The CPU request is stable through the falling CPU edge, a toggled falling-edge marker tells graphics where the CPU tick is, and the reply is registered before the next rising CPU edge |
| CPU 32 MHz | SDRAM 96 MHz | [cons32_psx_port.sv](../../fpga/memory/compact/cons32_psx_port.sv). One request slot handed over by a `sent`/`ack` toggle pair. Three controller ticks per CPU tick |
| Sound 32 MHz | SDRAM 96 MHz | `gus_port` in [fpga/sound/compact](../../fpga/sound/compact/gus_port.sv). One PCM word in flight, with two-register toggle handshakes in each direction |
| CPU 32 MHz | Synthesizer 64 MHz | [cons32_audio_endpoint.sv](../../fpga/sound/compact/cons32_audio_endpoint.sv). Register writes are staged on CPU edges and handed to the 64 MHz DSP. The DSP's output samples are captured back on the CPU clock at each sample tick, where the PCM mixer runs |
| CPU 32 MHz | Video 25.6 MHz | [cons32_boot_video.sv](../../fpga/io/compact/cons32_boot_video.sv). Text bytes are written into a dual-clock RAM and read on the video clock |

### Asynchronous edges

The MiSTer framework's HDMI and audio PLLs, the HPS user clock, the HPS SPI clock and the other 50 MHz inputs form a separate asynchronous clock group in the SDC. Only these signals cross into or out of it:

| Signal | Synchroniser |
|---|---|
| Host reset request (`RESET`) | `warm_catch` catches even a short pulse with an asynchronous preset, then `warm_pipe` passes it through two CPU-clock registers ([cons32_board_sync.sv](../../fpga/mister/compact/cons32_board_sync.sv)) |
| User and disk LEDs | Registered on the CPU clock, then two 50 MHz registers. The delay is bounded to 12 ns by the SDC |
| Scaler blank (`FB_VBL`) and text mode select | Two graphics-clock registers each. The scaler input switches between the startup console and the framebuffer only at a scaler blank |
| Scaler reset | The adapted scaler adds a second reset register (`i_reset_meta`) |
| Audio samples | The framework's audio output samples the core's stereo outputs on its own PLL |

## Reset and start-up

There is one cold reset and one warm reset.

- **Cold reset** follows PLL lock. `cold_pipe` holds three CPU-clock registers high until the PLL locks, then releases them on a shared CPU edge. Cold reset clears the SDRAM regions, trains the PHY and starts the loaders.
- **Warm reset** comes from the menu's *Warm reset* item (`status[0]`), the board's user button or the host reset line. The machine finishes the transaction it has accepted, parks the CPU and the bus, then applies the reset. Warm reset keeps main RAM and sample RAM. It does not retrain the PHY.
- **Uploads park the machine.** While a microcode, native or ROM download is active, the machine is held parked. `ioctl_wait` back-pressures the HPS until the loader has accepted each word.
- **The graphics interlock.** After machine reset the CPU and both DMA lists wait until graphics reports ready once. The signal passes through two CPU registers. Only machine reset rearms it, and a later loss of graphics readiness cannot reset or stall the guest ([decision](../decisions.md#local-backpressure)).
- The CPU starts when SDRAM is initialised, graphics has been ready once, and a complete valid microcode image is loaded. An interrupted or rejected microcode upload holds the CPU in reset until the next good load.

## HPS interfaces

`hps_io` runs on the CPU clock and in wide (16-bit) mode. The menu string in `emu.sv` defines what the MiSTer menu offers:

| Menu item | Index | Extension | Goes to |
|---|---|---|---|
| Load microcode | 1 | `.uco` | `cons32_download`: a C32U v4 image into the writable control store and dispatch RAM |
| Load native image | 2 | `.c3n` | Native loader: a C32N v7 image into main RAM. The rest of RAM is cleared |
| Load ROM | 3 | `.rom` | ROM loader: a raw 128 KiB image to `FFFE0000` |
| Boot disk | S0 | `.img`, `.vhd` | I/O adapter target 0 |
| System disk, User disk, Disk 3–9 | SC1–SC9 | `.img`, `.vhd` | I/O adapter targets 1–9. MiSTer mounts them again at the next start |
| Warm reset | `status[0]` | | Warm reset, as above |

At start Main_MiSTer sends `boot0.rom` and `boot1.rom` from the core's folder, as indices `00` and `40`. The core treats them as the native image and the microcode, in that order. It also mounts `boot0.vhd` from the folder in `S0`. A folder holding these three files therefore starts unattended, with the system and user disks the menu remembers.

**Downloads.** The HPS streams 16-bit words with an address. A loader stalls the stream through `ioctl_wait` when SDRAM is busy. The microcode image format is in [spec/microcode/format-v4.md](../../spec/microcode/format-v4.md).

**Disks.** Ten image slots carry the I/O adapter's targets 0 to 9. Each slot latches its image's size in whole 512-byte blocks and MiSTer's read-only flag when the menu mounts it, and the mount raises a unit attention for the guest. For each block step the storage slot asks the HPS for one block of one slot by LBA (logical block address). The HPS fills or drains the shared buffer, which is published to the guest in one step when complete. Absent media, blocks past the end of the image, writes to a read-only image, short reads and a remount during a transfer report MEDIUM ERROR. Host latency varies, so the guest waits for IRQ 3 rather than timing.

**Input.** The PS/2 keyboard stream, the mouse and four gamepads (buttons, both sticks and both triggers) each have an adapter on the CPU clock. They share one push into the system slot's event FIFO, with priority keyboard, then mouse, then gamepads. A gamepad port reports itself present on its first change. The event formats are in [devices](devices.md).

**Video and audio out.** The startup console drives the framework's VGA-style input at 25.6 MHz with a 4:3 aspect ratio. V2 scanout writes the framebuffer in DDR3 and sets the scaler's framebuffer registers. The core's signed 16-bit stereo goes to the framework's audio output.

**LEDs.** The user LED lights when the CPU has halted. The disk LED lights during block transfers on any slot.

## Checks

The board has two independent isolation checks. Both must pass before an image goes on a board ([decision](../decisions.md#every-boundary-is-registered)).

**At elaboration.** [bus.sh](../../fpga/test/compact/bus.sh) stages the compact sources, elaborates `cons32_machine` with Verilator for 16 MiB and 32 MiB RAM, and runs [isolation.py](../../fpga/test/compact/isolation.py) over the XML. It traces the true sources of machine inputs, grant registers, DMA configuration and graphics request and reply registers through logic and enables, so a matching port list alone cannot pass. It also compares the port list against [compact-ports.md](../../fpga/mister/compact-ports.md).

**After fit.** [report-isolation.tcl](../../fpga/mister/report-isolation.tcl) asks TimeQuest for the worst direct register path in each direction between each pair of devices, with no timing exceptions. It writes `output_files/isolation.tsv`. `NONE` means no direct path. `PATH` gives the worst slack of an allowed path. `UNEXPECTED` marks a forbidden path and fails the check even when its slack is positive.

The RTL simulations, run from the repository root with Verilator 5 on Linux:

| Script | What it checks |
|---|---|
| [memory.sh](../../fpga/test/compact/memory.sh) | SDRAM transactions against a C oracle, both chips, prefetch, PCM traffic, warm reset and ROM upload |
| [bus.sh](../../fpga/test/compact/bus.sh) | Isolation, the port contract, the SDRAM PHY with a chip model, and the bus with DMA, audio, graphics and interrupts |
| [test.sh](../../fpga/test/compact/test.sh) | The whole machine. `--boot` loads the native image through the 16-bit loader, mounts the shell disk and waits for `ver`. `--disk-boot` boots cold from `S0` through the disk loader, reads the kernel from FAT and checks that `ver` runs in user mode. `--mmu` runs the protected guests |
| [system-io-test.sh](../../fpga/test/system-io-test.sh), [mister-machine-test.sh](../../fpga/test/mister-machine-test.sh) | The I/O adapter, native I/O, lists and sound against the model, from versioned full-core fixtures |
| [phy-delay.sh](../../fpga/test/compact/phy-delay.sh) | The PHY's first-beat training across a sweep of simulated board delays |
| [scaler_test.py](../../fpga/test/compact/scaler_test.py) | The adapted scaler against the original VHDL, cycle for cycle (needs GHDL) |

None of these measures real setup or hold times. Check placement and TimeQuest before testing on a board. To test the display path alone, load [bands.uasm](../../fpga/test/compact/bands.uasm) assembled as `Bands.uco` after a core reload. It draws eight bands from white to black.

## Installing on a MiSTer

The core names itself `CONS32` in its menu string, so the MiSTer menu looks for its files under `games/CONS32`. Copy `output_files/CONS32.rbf` to `_Computer/CONS32.rbf`, or to another name that starts with `CONS32`. Use a fresh folder for each build, because the kernel, microcode and disks must come from the same software build. Never rebuild over a user disk in use.

**Automatic disk boot.** This is the normal way to run the protected system.

| Build output | Copy to `games/CONS32` as | Role |
|---|---|---|
| `build/boot0.rom` | `boot0.rom` | Native disk loader. Reads `/KERNEL` from target 0, or `/KERNEL.OLD` if that fails |
| `build/boot1.rom` | `boot1.rom` | The MMU microcode |
| `build/boot0.vhd` | `boot0.vhd` | Boot disk, mounted in `S0` by itself |
| `build/system0.vhd` | any name | System disk with `/BIN` and `/SYS`, selected once in the System disk slot |
| `build/user0.vhd` | any name | User disk, mounted as `/HOME`, selected once in the User disk slot |

The native loader polls TEST UNIT READY until `S0` holds an image, and the kernel probes the other slots as it starts. With `S0` alone, put `/KERNEL` on a copy of the system disk, which then supplies `/` as well.

**Loading by hand.** Copy `build/kernel.c32n` as `Kernel.c3n`, `build/native-stack-v6-mmu.c32u` as `Native.uco` and `build/shell.img` or `build/system.img` as a disk image. In the core's menu, mount the disk as the Boot disk, load the native image, then load the microcode last. The CPU starts when it is accepted.

Type `ver` in the shell to check the system. *Warm reset* restarts the loaded microcode with memory kept.

## Limits

- The fabric is 92% full by ALMs with 8 PP groups and the split CPU, and timing closes only for some placement seeds. No current fit exists for 12 groups with the split CPU.
- The post-fit isolation audit fails on four device pairs: the sequencer lists reach the native loader, the ROM loader and RAM, and the CPU snoop merge reaches interrupt pending bit 8. All have positive slack, but the build script reports these.
- The core needs the dual-chip SDRAM board. A 32 MiB module cannot hold main RAM, the sample store and the ROM.
- The SDC's board delays are assumptions. They have not been measured on a board.

## Planned

Approved and in progress, not yet in the board build:

- A branch predictor, a radix-4 divider and a five-stage CPU pipeline. The board's split CPU already instantiates a first branch predictor (`cons32_predict.sv`) and radix-4 divider (`cons32_radix4.sv`), but neither upgrade is finished, and the five-stage pipeline is not in the board build. See [fpga/processor/split](../../fpga/processor/split/README.md) and [CPU](cpu.md).
- The hardware specification freezes once the SDRAM work is finished ([decision](../decisions.md#clock-and-approved-cpu-upgrades-owner)).

## Where it lives

| What | Path |
|---|---|
| Board hardware contract | [spec/devices/mister-compact-v2.md](../../spec/devices/mister-compact-v2.md) |
| Board wrapper, PLL and menu | [fpga/mister/compact/emu.sv](../../fpga/mister/compact/emu.sv) |
| Storage slot and I/O adapter | [fpga/io/compact/cons32_csc_system.sv](../../fpga/io/compact/cons32_csc_system.sv) (`cons32_csc_disk`), [fpga/io/cons32_disk.sv](../../fpga/io/cons32_disk.sv), [fpga/io/cons32_adapter.sv](../../fpga/io/cons32_adapter.sv) |
| Machine interconnect | [fpga/mister/compact/cons32_machine.sv](../../fpga/mister/compact/cons32_machine.sv) |
| Board synchronisers | [fpga/mister/compact/cons32_board_sync.sv](../../fpga/mister/compact/cons32_board_sync.sv) |
| Microcode loader | [fpga/mister/cons32_download.sv](../../fpga/mister/cons32_download.sv) |
| Build script and staging | [fpga/mister/build.ps1](../../fpga/mister/build.ps1), [fpga/mister/compact.py](../../fpga/mister/compact.py), [fpga/mister/files.qip](../../fpga/mister/files.qip) |
| Timing constraints | [fpga/mister/cons32.sdc](../../fpga/mister/cons32.sdc) |
| Post-fit reports | [fpga/mister/report-isolation.tcl](../../fpga/mister/report-isolation.tcl), [report-sdram.tcl](../../fpga/mister/report-sdram.tcl), [report-violations.tcl](../../fpga/mister/report-violations.tcl), [report-audio.tcl](../../fpga/mister/report-audio.tcl) |
| Scaler adaptation | [fpga/mister/board_scaler.py](../../fpga/mister/board_scaler.py) |
| Board build reference | [fpga/mister/README.md](../../fpga/mister/README.md) |
| CSC bus notes | [fpga/mister/csc-io.md](../../fpga/mister/csc-io.md) |
| Board RTL tests | [fpga/test/compact/](../../fpga/test/compact) |
| Build records | [archive/mister-builds/](../../archive/mister-builds) |
| C model of the machine | [hardware/](../../hardware) |

### RTL file layout

[compact.py](../../fpga/mister/compact.py) builds the board from these folders. Files at the top of each folder belong to the shared or older profile, and only the ones `compact.py` names are staged for the board.

| Folder | Holds | Staged for the board |
|---|---|---|
| [fpga/processor](../../fpga/processor) | CPU | `compact/` (CPU, CSC, caches, MMU, DMA dispatch), `split/` (native pipeline, execution unit, multiplier, branch predictor, radix-4 divider), and `cons32_context.sv`, `cons32_word_valid.sv` |
| [fpga/memory](../../fpga/memory) | SDRAM | `compact/` (the PSX-derived 96 MHz controller and its port) and `cons32_ram_bus.sv` |
| [fpga/graphic](../../fpga/graphic) | V2 graphics | `compact/`, staged as `gfx/` |
| [fpga/sound](../../fpga/sound) | Sound | `compact/` (PCM voices and the audio endpoint) and `synth/` (the 64 MHz synthesizer) |
| [fpga/io](../../fpga/io) | Devices and loaders | `compact/` (system slot, storage slot, interrupts, boot console, DMA lists) and the shared I/O adapter, disk, input, timer, text and loader files |
| [fpga/mister](../../fpga/mister) | Board | `compact/` (wrapper, machine, synchronisers), `cons32_download.sv`, the SDC and the build scripts |
