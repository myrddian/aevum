<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# MiSTer CPU and SDRAM bring-up

The MiSTer `sys_top` instantiates the CONS-32 `emu` with the DE10-Nano pinout.
In the original profile one PLL generates the 128 MHz memory controller and
25.6 MHz video clocks. Its SDRAM controller supplies the 16 MHz CPU clock. The CPU sees the default 16 MiB
of guest RAM on the 128 MiB XS-DS module. Unmapped accesses receive a bus
error. The machine includes writable microcode, native RAM and ROM loaders,
two timers, input events, a mounted disk, one CPU-local command list and the
[stereo sound device](../sound/README.md). The raster displays the MiSTer file menu.

## Compact V2

### Protected disk boot

Build the [kernel v20 split](../../spec/abi/kernel-v20.md#images) with
`make CC=clang split-images`. Use a fresh directory for the two ROMs and three
disks. Never rebuild over an active user disk.

| Build file | Core input | Guest role |
| --- | --- | --- |
| boot0.rom | Native loader, index 0x00 | Read and relocate the kernel |
| boot1.rom | Microcode, index 0x40 | MMU execution |
| boot0.vhd | S0 | /BOOT with /KERNEL and optional /KERNEL.OLD |
| system0.vhd | SC1 | / with /BIN and /SYS |
| user0.vhd | SC2 | /HOME |

The host loads the two ROMs and mounts S0 automatically. Select system0.vhd and
user0.vhd once in the System disk and User disk slots for the same core name.
The host remembers those paths. With S0 alone, put /KERNEL
on a copy of the system disk. S0 then supplies / as well. The native loader polls TEST UNIT READY
until the host mounts S0. The kernel probes the remaining slots during startup.

Run `CC=clang sh fpga/test/compact/test.sh --disk-boot` for a cold S0 boot in Verilator.
The test reads the kernel from FAT, issues `ver` via the input FIFO and checks both the
reply and execution in user mode. Run `make CC=clang test-volumes` for the three-target
boot, fallback to /KERNEL.OLD, protected FSCK and per-volume writes in the emulator.

### Protected board verification

The DE10-Nano ran the [seed 8 adapter core](../../docs/GAPS.md#hardware-evidence-and-remaining-audit-findings)
with software `9367faa` and kernel SHA-256
`218f5c4afc513babcb625f527fd22dba107f501a918d08e7b3cb88fa85ac4dc6`.
The host verified the bitstream, ROMs and three fresh disk images by SHA-256 before use.
The guest writes to the user disk during normal use.

An explicit launcher first selected S0, SC1, SC2, F2 and F1. The host saved the two SC
paths. For the automatic test a separate set used copies of those slot records pointing
to its own system and user images. The complete launcher was

```xml
<mistergamedescription>
  <setname>CS32U9367</setname>
  <rbf>_Computer/CONS32_User9367</rbf>
</mistergamedescription>
```

On both launches the host opened the three disks under `games/CS32U9367`. The two ROMs
in that folder supplied the loader and MMU microcode. Both 1024×768 framebuffers had
CRC32 `17165dfc` at the initial desktop. The shell's `ps` listed GUI as task 2 and the
active shell as task 5. Running `run /bin/tst/badptr` produced

```text
TRAP task 6 BADPTR: user status 82 reason 12 at 00010010 address 01000000
exit -1
```

In that same shell, `run /bin/tst/hello` printed `HELLO from HolyC32` and exited 0.
The `ver` command reported kernel and shell 0.1.0+0. Both framebuffers then had
CRC32 `a660eb37`. After the second automatic launch, the shell changed directory to
`/BOOT`, then `/HOME`, then `/` and ran HELLO again with exit 0. The automatic
launcher exercised the boot indices without F1/F2 actions. This test did not
capture the relative timing of the host transfers.

### 32 MiB RAM and 4 MiB PCM board check

The split-native build with eight PP groups and placement seed 8 booted the
protected desktop on the DE10-Nano. The launcher `CONS32-Auto3204.mgl`
selects `CONS32_Mem3204.rbf` and the separate `CS32M3204` disk set.
The RBF SHA-256 is
`21c491ddf2e5aa2d5b5baf33bafa884a25eb615b2d8adf2815b23c8414b6b439`.

| Quartus 23.1 fitting result | Previous seed 8 | 32 MiB + 4 MiB |
| --- | ---: | ---: |
| ALMs | 38,692 | 38,704 |
| Registers | 35,007 | 35,079 |
| M10Ks | 502 | 502 |
| DSP blocks | 68 | 68 |
| Pins | 145 | 145 |

Worst setup was +0.043 ns and worst hold was +0.070 ns. Pin, SDRAM
and audio checks passed. The build script still returns failure from
the isolation audit. It reports the [four known pairs](../../docs/GAPS.md#hardware-evidence-and-remaining-audit-findings)
at four corners for both setup and hold. Minimum slack was +3.427 ns
from lists to the native loader, +3.648 ns to the ROM loader, +2.391 ns
to RAM and +2.363 ns from the CPU snoop merge to interrupts.

The board verified the ROMs, RBF, launcher, mount records and three fresh
disk images by SHA-256 before launch. The protected RAMTEST returned 0
after checking 32 sample words and cursor wrap. The shell reported
32 MiB RAM, with 24,380 KiB free in the 29,160 KiB page pool.
Both 1024×768 framebuffers had CRC32 `3b3034f3` after the test.

### CPU profile

For the integrated [CPU MMU](../processor/split/mmu.md), pass
`-CompactV2 -SplitNative` to [build.ps1](build.ps1). This enables the split
execution unit, CPU caches and page walker together. The board defaults to
32 MiB RAM, 4 MiB PCM sample storage, 32 MHz CPU and CSC, 96 MHz SDRAM
and eight PP groups. The [SDRAM layout](csc-io.md) needs 36.125 MiB
including ROM backing on the dual-chip module. A 32 MiB module is too small.

Build the protected memory test with `make build/compact-ramprobe`. Install it
as `/BIN/TST/RAMTEST` on a test system image. With audio idle, run
`run /bin/tst/ramtest` in the shell. It checks RAM_SIZE, reserves the full
sample store through LIBSND and tests both ends of each 256 KiB window
through the PCM port. It restores the tested words and the byte cursor.

Build the matching image with `make build/native-stack-v6-mmu.c32u`.
Load it as Native.uco only on this CPU profile. The bitstream contains the
hardware. The host supplies the trusted microcode separately. The existing
kernel remains privileged until it sets up page tables and enters user mode.
See [control and regression tests](../processor/split/mmu.md#verification).
[Build 76b](../../archive/mister-builds/compact-76b.md) exceeded LAB capacity before routing.
[Build 77](../../archive/mister-builds/compact-77.md) fits with RAM-based CPU caches. Timing and
device isolation still fail. Keep this build off the board.
[Build 78c](../../archive/mister-builds/compact-78.md) removes the supervisor paths and passes hold
timing. Setup and four isolation pairs still fail. Keep 78c off the board.
[Build 79](../../archive/mister-builds/compact-79.md) registers microcode memory responses and routes
RET around the ALU. CPU and SDRAM setup checks and four isolation pairs
still fail. Keep 79 off the board.
[Build 80](../../archive/mister-builds/compact-80.md) closes 32 MHz CPU and CSC timing and SDRAM
setup. Three SDRAM holds, four graphics setup endpoints, two audio holds
and four isolation pairs still fail. Keep 80 off the board.
[Build 81](../../archive/mister-builds/compact-81.md) registers the PP receive port. Both directions
pass isolation and the 64 MHz domain meets timing. CPU setup, SDRAM hold
and four other isolation pairs still fail. Keep 81 off the board.
[Build 82](../../archive/mister-builds/compact-82.md) closes CPU setup and SDRAM hold. The dispatch
target RAM is isolated from bus and instruction-cache updates. Graphics
MMIO setup and four isolation pairs still fail. Keep 82 off the board.
[Build 85d](../../archive/mister-builds/compact-85d.md) adds draft PR 102 and isolates graphics startup
from saved palette and DDR operations. Seed 4 passes all timing corners.
Four device isolation pairs still fail. The [board test](../../archive/mister-builds/compact-85d.md#physical-boot-test)
found shifted SDRAM reads and no boot.
[Build 86](../../archive/mister-builds/compact-86.md) trains the first read beat on each SDRAM chip
before clearing RAM. The [delay sweep](../test/compact/phy-delay.sh)
covers both early and normal responses.

[Build 71b](../../archive/mister-builds/compact-71b.md) uses the [32 MHz CPU and CSC](../../archive/adr/0066-compact-csc.md),
the [v7 register ABI](../../spec/abi/c-calling-v7.md) and a four-word SDRAM
read-ahead buffer. Rebuild the disk, kernel and microcode together. The historical
filename `native-stack-v6.c32u` now carries C32U4. Use C32N7 for the compact loader.
The original CPU lockstep test needs a matching v6 checkout via `REF_ROOT`.
For the current compact CPU use [private.sh](../test/compact/private.sh)
and [bus.sh](../test/compact/bus.sh).

### System block diagram

[Open the full-size diagram](../../archive/research/machine-review/compact-v2.svg) for
build 51 (`33b5caff`). It follows the [compact source selection](compact.py),
[MiSTer wrapper](compact/emu.sv) and [machine interconnect](compact/cons32_machine.sv).
The outer box encloses the core. The MiSTer scaler and audio interface belong to the
surrounding FPGA framework. SDRAM and DDR3 are separate external memories.

![Compact V2 CPU, DMA, guest bus, I/O, audio, graphics and memory paths](../../archive/research/machine-review/compact-v2.svg)

**Boot and control.** The host loads microcode into the CPU and writes native and ROM
images through the SDRAM controller. After machine reset, the CPU and both DMA lists
wait for the first synchronized graphics-ready signal. During normal execution a busy
graphics port can hold a bus transfer while the audio sample clock continues.

**Guest accesses.** The [arbiter](../processor/compact/cons32_dual_cpu_port.sv)
gives the CPU priority. Two DMA lists share the remaining grants, one word at a time.
Both use the same 32-bit byte addresses as the CPU. The decoder distinguishes RAM,
ROM and memory-mapped I/O before forming any local index. A successful DMA store to
main RAM [also reaches the CPU](../processor/compact/cons32_dual_soc.sv) for coherence.
The [audio mixer](../sound/compact/cons32_audio_endpoint.sv) accesses sample storage
through a separate port on the [SDRAM controller](../memory/compact/cons32_sdram.sv).

**One graphics frame.** [Follow the graphics block diagram](../../archive/research/machine-review/compact-graphics.md)
from list submission to the scaler. The [compact profile](../../spec/devices/mister-compact-v2.md)
has one indexed raster. The CPU has no direct mapping of VRAM.

1. Software uploads assets through a FIFO, fills a free descriptor and command slot,
   then writes `COMMIT`. The two graphics slots are independent of the two DMA lists.
2. The [command processor](../graphic/compact/vr_cp.sv) checks commands as it executes
   them and issues work to the pixel processor or blitter. The four pixel lanes use
   [local storage](../graphic/compact/vr_scratch.sv) with 64 KiB of input, 16 KiB of
   map data and [two 32 KiB output bands](../graphic/compact/risk_bands.sv).
3. At `ENDB` the [blitter](../graphic/compact/vr_blitter.sv) packs the current band's
   visible rows into VRAM writes. Uploads, refills, blits and scanout share the
   [graphics memory fabric](../graphic/compact/vr_fabric.sv).
4. Guest publication and the physical display switch are separate events.
   [Scanout](../graphic/compact/vr_scanout.sv) reads the selected raster, applies the
   palette and Copper changes, then writes an XRGB8888 framebuffer through the
   [DDR bridge](../graphic/compact/vr_ddr_bridge.sv). The scaler switches at its own
   blank. The [boot console](../io/compact/cons32_boot_video.sv) supplies an alternate
   RGB input from mirrored text writes.

### PP64 reference

PP64 is the compact V2 reference on DE10-Nano. It keeps one four-lane
pixel processor, eight groups and 64 KiB of input TRAM. See
[ADR 0064](../../archive/adr/0064-four-lane-pp-compute.md), the
[guest interface](../../spec/graphics/pp-compute.md) and the
[fit and board tests](../../archive/research/machine-review/pp-compute-results.md#board-qualification).

Use the standard compact build with the default seed and group count.
Run the following command on the host to build the matching disk, kernel
and microcode. The disk includes the production PP driver and PPCHECK.

~~~sh
make CC=clang build/ppcheck.img build/kernel.c32n build/native-stack-v6.c32u
~~~

For a separate installation, copy the fitted CONS32.rbf to
_Computer/CONS32_PP64.rbf. Under games/CONS32/PP64, copy ppcheck.img
as Shell.img, kernel.c32n as Kernel.c3n and native-stack-v6.c32u as
Native.uco. Mount the disk, load the kernel and load the microcode last.
Run the commands below from the guest shell. Wait for each program to
exit before starting the next. AFTERGLOW lasts three minutes. Q exits
RAILBALL. Each command should return an exit status of zero.

~~~text
run ppcheck compute
run ppcheck compute
run /demo/afterglow
run railball
run ppcheck compute
~~~

### Board configuration

The [compact PLL](../../archive/adr/0066-compact-csc.md) supplies the
32 MHz CPU and CSC, 128 MHz memory controller, 64 MHz graphics and synthesis,
and 25.6 MHz video clocks. SDRAM pins run at 64 MHz.
The CPU clock is an input to both the machine and the memory controller.
The [programmable audio endpoint](../sound/synth/README.md#compact-board)
shares the 64 MHz PLL output. Its reset, local registers and sample deadlines
are independent of the graphics engine. See [build 61b](compact-audio.md) for
the placement, timing and verification record.
[Build 62](compact-multiply.md) adds the signed wide CPU multiply and
records the placement and timing change from 61b.
[Packed VRAM blits](compact-blitter.md) covers the copy engine, transparent
lanes, logic operations, overlap handling and the 640 × 384 replay.
[Build 64](../../archive/mister-builds/compact-64.md) registers SDRAM masks and records the
timing-closed fit and RAILBALL measurements from a physical board.
[Build 66](../../archive/mister-builds/compact-66.md) covers TILE handoff, independent TRAM writes,
the pre-fit path checks and the deferred CPU timing review.

The [47a PP schedule and board fit](../../archive/research/compact-v2-pp-issue.md)
overlap instruction reads with launch and retirement. The compact build
disables physical register retiming to preserve the CP issue boundary.

The [build 46 input cache](../../archive/research/compact-v2-input-cache.md)
uses the 64 KiB input store for managed PP reads and explicit scratch.
See the frame replay comparison with build 45 for the effect on DDR demand.

[Run 38c placement and timing](compact-fit.md) covers the whole board
before [SDRAM buffering](../../archive/adr/0051-compact-sdram.md). See the
[40b timing and earlier comparisons](compact-sdram.md) for cache and wait measurements.
The [input buffer](../../archive/adr/0052-sdram-capture.md) uses a 64 MHz
SDRAM pin clock while retaining the 128 MHz controller. The
[compact memory sequence](../../archive/adr/0057-sdram-columns.md) issues
separate commands for the low and high halfwords. The compact
profile stages its own controller. The original profile keeps its fixed waits.

Pass `-CompactV2` to the build command below to select the
[compact board](../../spec/devices/mister-compact-v2.md). This profile uses
Python 3 on PATH and the font from `make build/font8x16.bin`. It enables the
MiSTer framebuffer, two basic DMA lists and the 12-channel PCM engine.
Omit `-ClockWait`. Standard fitting is the default. Adding `-FastFit`
disables fitting netlist optimizations. The default profile and its
command options are described below.

See the [44a standard fit and expansion estimates](compact-expansion.md)
for the routed board budget, timing checks and hardware test limitations.

### Compact board boundaries

The compact build [adapts the staged scaler](board_scaler.py) after
checking its normalized SHA-256 against the pinned template. It keeps
all filter modes, the same pixel timing and the upstream notices.
The source checkout stays unchanged. The [board synchronizers](compact/cons32_board_sync.sv)
capture short host reset requests and return LED levels at 50 MHz.
See the [board timing decision](../../archive/adr/0056-mister-wrapper.md).

For a cycle comparison with GHDL on PATH, give the test the original
file from the pinned template. It builds a temporary scaler and uses
the actual VHDL for the changed arithmetic and reset stages.

```sh
python3 -B fpga/test/compact/scaler_test.py /path/to/Template_MiSTer/sys/ascal.vhd
```

The [bus regression](../test/compact/bus.sh) checks the sources of
machine inputs, grant registers, DMA configuration and graphics request
and response registers in Verilator's elaborated XML. It follows logic
between pins, including the enables on registered transfers. A matching
list of port names and widths alone cannot pass this check.

The compact build checks [device isolation](../../archive/adr/0053-compact-isolation.md)
with [TimeQuest](report-isolation.tcl) after fitting. See
`output_files/isolation.tsv` for both directions of each device pair.
`NONE` means no direct timed register path was found. `PATH` reports the
worst slack for that pair. `UNEXPECTED` fails the check even for positive
slack. Rows overlap where a check targets a specific register.
This checks the fitted clock constraints. The bus regression separately
exercises a video-only reset, a delayed boot, a stalled CPU transaction
and a stalled DMA write while checking independent PCM progress.
See the [41e board results](compact-isolation.md) for fitted resources,
the comparison with 40b and 41b, and the remaining timing failures.

See the [43a CP fixes and clock results](compact-clocks.md) for the
routed isolation check and SDRAM reply timing analysis.
See the [42a and 42b fit and CP interface review](compact-dispatch.md)
for the endpoint counts and outstanding protocol and timing failures.
The [graphics pipeline](../../archive/adr/0054-compact-graphics-dispatch.md)
adds checks from MMIO to device registers, drain to command walker
and walker to PP and blitter. The bus test also exercises the issue
register and parallel input and map TRAM reads.

### Timing across the board

To analyse a previous placement without recompiling, run the following
from the repository root with Quartus on PATH and `$Build` set to the
fitted directory. The compact build runs both steps automatically.

```powershell
quartus_sta -t fpga/mister/report-violations.tcl $Build
python -B fpga/mister/violations.py $Build
```

`output_files/violations.tsv` records the worst failing path at each
endpoint in each available operating condition, across all timed
clocks, for setup, hold, recovery and removal. There is no top-N cap.
`output_files/violation-groups.tsv` keeps the worst corner for each
endpoint and check, then groups by source register, combining vector
bits and synthesis replicas. Each row includes the worst example and
its clock names. A group can contain multiple causes. Other paths to
the same endpoint can surface after a fix. Use the ordinary STA report
to check unconstrained paths and minimum pulse widths separately.

Build the guest images and run the compact RTL smoke tests with Verilator 5
on Linux from the repository root.

```sh
make build/cons32-microasm build/font8x16.bin build/kernel.c32n build/native-stack-v6.c32u \
    build/shell.img build/system.img build/compact-probe
sh fpga/test/compact/memory.sh
sh fpga/test/compact/bus.sh
sh fpga/test/compact/test.sh
sh fpga/test/compact/test.sh --boot
build/cons32-microasm fpga/test/compact/bands.uasm >build/Bands.uco
```

Copy the RBF under `_Computer` and keep the guest files together under
`games/CONS32`. Use a fresh folder for each build. Rename copies of
`kernel.c32n` and `native-stack-v6.c32u` to `Kernel.c3n` and `Native.uco`.
Mount `shell.img`, load the native image, then load microcode last.
Check the shell with `ver`. To test the raster alone, reload the core and
load `Bands.uco`. Expect eight horizontal bands from white to black.
Use the shell for bring-up. The desktop needs software text and cursor
support for this profile.

The memory test compares completed transactions with the C oracle, counts
wait edges and checks both chips, prefetch redirection, PCM traffic,
warm reset and ROM upload. It requires a full NOP cycle of chip selection
before a command. The bus test checks the [port contract](compact-ports.md) and the CPU address
lines. It drives the CPU through all six DMA instructions, stereo audio,
a paused sample transfer, graphics submission and interrupts. The boot
tests exercise image downloads and disk sectors separately from the
CPU boot test. The latter preloads RAM, shortens cold clears and models
DDR and scaler blanking. It runs `ver` and a guest probe from a temporary
copy of the shell disk. The probe opens both raster libraries and checks
the twelfth PCM channel, staged instrument changes and both DMA banks.

The separate `--boot` test keeps the production memory clear lengths,
mounts the unmodified shell disk and transfers the native image through
the loader's 16-bit interface with backpressure. It waits for the loader
to clear the rest of memory, loads the microcode and checks that the
shell responds to `ver`. The SDRAM chips, scaler, DDR service, disk and
input are simulated. This test does not measure physical setup or hold
times. Check placement and TimeQuest before testing a card.

## Building and exercising the image

Run with PowerShell, Git, tar and Quartus Prime Lite 23.1 for Cyclone V.
Supply a local Template_MiSTer Git checkout and a fresh output directory.

```powershell
./fpga/mister/build.ps1 -Template D:/Github/CONS32/Template_MiSTer -Build D:/work/cons32-board -Quartus C:/intelFPGA_lite/23.1std/quartus/bin64/quartus_sh.exe
```

The default list executes END, MOVE, COPY, SIGNAL, LOOP and JUMP. Pass `-ClockWait`
to add CPU-clock WAIT (mode 0) and timed MOVE (mode 5). Software admits the command
targets, loop structure and deadlines. Both builds use the shared data bus and
poll the channel's sticky EVENTS register. STREAM and PUBLISH are reserved.

Pass `-FastFit` to request the Quartus fast fitter with the same clock and
pin constraints. The default uses the pinned template's standard fitter.

For a compact placement trial, add `-CompactV2 -PlacementSeed 3` and
use a fresh build directory. The seed changes only the generated
Quartus project. Keep the same template, RTL, clock constraints and
fitter effort when comparing seeds. Check the complete board reports
for each placement. A generated RBF alone does not establish timing.
See the [PP64 fit results](../../archive/research/machine-review/pp-evolution.md).

The script exports the pinned framework, supplies the Quartus 17 IP manifest
under the Quartus 23 selector name in the build directory, and compiles
`output_files/CONS32.rbf`. The final TimeQuest pass writes
`output_files/sdram-pins.tsv`. The source template checkout is read-only
during the build. [Pinned MiSTer template](https://github.com/MiSTer-devel/Template_MiSTer/tree/d6324f239f43d3b357ddcd82326e10533e32af6e)

The **Load microcode** menu accepts a C32U v3 image with the three-character
extension `.uco`. The CPU starts after SDRAM initialization and a complete
valid upload. An interrupted or rejected upload holds the CPU in reset until
the next successful load. **Warm reset** restarts the loaded microcode and
preserves main RAM and sample RAM. The user LED lights on HALT.

The existing memory demo is a standalone payload. Assemble and simulate it with:

```sh
make build/memory-demo.c32u
sh fpga/test/mister-machine-test.sh build/memory-demo.c32u
cp build/memory-demo.c32u memory-demo.uco
```

The integration test drives the MiSTer download strobes and addresses into the
synthesizable machine, including a truncated transfer, then runs the CPU
against both SDRAM chip models. It checks the C reference result of
`0xffff01ff` in A2 on halt edge 13, then repeats after a warm reset. The test also downloads a sound program
and checks both stereo outputs. Assemble that payload for the file menu with
`build/cons32-microasm fpga/test/sound-demo.uasm > sound-demo.uco`.

## Boot and guest I/O

For the original CPU profile, mount its 32 MiB raw disk image if needed, upload the
optional raw 128 KiB ROM with **Load ROM**, then upload the C32N v6 program with
**Load native image**. Use a copy with the three-character extension `.c3n`.
Load the native-stack microcode last as a `.uco` file. Loading a native
image clears the remaining guest RAM. Warm reset preserves the loaded memory.

The OSD has ten image slots, one per target of the I/O adapter
([peripherals v15](../../spec/devices/mmio-v15.md), [ADR 0074](../../archive/adr/0074-scsi-style-io-adapter.md)):
**Boot disk** is `S0`, target 0, and **System disk**, **User disk** and **Disk 3**–**Disk 9** are
`SC1`–`SC9`, which MiSTer mounts again at the next start. Each takes `.img` or `.vhd`.
Main_MiSTer mounts `boot0.vhd` from the core folder into `S0` by itself, and sends
`boot0.rom` and `boot1.rom` as the native image and the microcode, in that order, so a
folder holding the three boot files starts unattended with the saved system and user
slots. See [board verification](#protected-board-verification). The v9 registers address
target 0. Host sector latency can vary. A complete read publishes the sector in one
operation. Absent media, out-of-image requests, read-only writes and short host reads
signal an error, as the C implementation does. The Mac Plus core uses
the same mounted-image approach behind its SCSI controller.
[Mac Plus](https://github.com/MiSTer-devel/MacPlus_MiSTer/blob/master/readme.md) ·
[Apple IIGS block-image wiring](https://github.com/MiSTer-devel/Apple-IIgs_MiSTer/blob/main/Apple-IIgs.sv)

The 4,800-byte text store and the two 512-byte sector buffers use explicit
Cyclone V block RAM. In the isolated I/O fit on the 5CSEBA6U23I7, the text
endpoint used eight M10Ks and 38 registers. The sector buffer used one M10K
and 129 registers. Those registers hold validity and bank state. The complete
isolated MMIO block, including both timers and the input FIFO, used 1,056 ALMs
and 453 registers with Quartus Lite 23.1std.1 fast fit.

The event FIFO accepts MiSTer keyboard packets with US-layout characters, mouse
motion and buttons, and four logical gamepad ports. MiSTer supplies controller
state. The adapter reports each port present on its first input change. The
two guest timers and the disk, input and sound sources feed the IRQ controller. Software polls list status and events.

The legacy four-channel profile (`LEGACY_LISTS=1`) can fetch RAM programs, issue synth writes, wait, signal, loop,
jump, stream PCM, copy disk sectors into RAM and copy legacy console rows from
RAM. `SYSTEM_FEATURES` returns 19: disk and console copies and the I/O adapter. Timed atomic
PCM packet support is deferred to retain the shared PCM stepper. Glyph rows
and graphics publication belong to the graphics implementation. The legacy
text cells are available to guest software while the raster remains blank.

Run `sh fpga/test/system-io-test.sh` to exercise the device endpoints, MiSTer
input packets and native boot. The runner compiles the same C guest for the
reference machine and Verilator and supplies matching key and media events.
`sh fpga/test/list-spacing-test.sh` checks reservation spacing, including cancelled
reservations and wrapping counters, against the C scheduler.

## External timing envelope

The constraints reference the forwarded clock **at the SDRAM_CLK FPGA pin**.
Read timing includes outbound clock flight and inbound data flight. Output
timing includes the difference between data and clock flight. The assumed
one-way range is 0–0.75 ns per board path. The inverted second chip select has
an additional 0–5 ns delay budget. These are engineering assumptions for this
analysis. Measured or layout-derived delays and actual I/O loading are needed
for module qualification.

| Path | Minimum external delay | Maximum external delay |
| --- | ---: | ---: |
| SDRAM to FPGA DQ, CL3 | 0.00 ns | 6.90 ns |
| FPGA write DQ, bank, address, RAS/CAS/WE | −1.55 ns | 2.25 ns |
| FPGA chip select, envelope of both chips | −1.55 ns | 7.25 ns |

The -7 chip requires 1.5 ns input setup and 0.8 ns hold. Its CL3 clock-to-data
maximum is 5.4 ns. The 0 ns minimum read constraint conservatively includes
first-beat bus turn-on. Inspect both setup and hold for each DQ direction.
The command-level chip simulation separately checks burst, refresh and
turnaround scheduling. [Alliance AS4C32M16SB timing, table 16](https://www.alliancememory.com/wp-content/uploads/AllianceMemory_512M_SDRAM_Bdie_AS4C32M16SB-7TXN-6TIN-7BIN__Rev1.4_June2024NK.pdf#page=22)

## Earlier COPY/END image

Quartus Lite 23.1std.1 fast fit produced a 3,063,604-byte MiSTer RBF with the composed
dispatcher and DMA. The fitter reports 19,203 ALMs needed, 22,477 ALMs used in final
placement, 21,486 registers, 93 M10Ks and 36 DSPs. The board pin audit verified 145
physical pins and zero virtual pins. The earlier four-channel fast fit used 34,375
ALMs needed on the same device. The change of sequencer profile accounts for the
different software capabilities in these images.

The 16 MHz standalone SoC met its internal timing constraint. The board build
failed the 128 MHz external SDRAM timing check. TimeQuest found paths for all
408 setup/hold checks. Worst setup/hold slack was −34.648/+1.774 ns for read DQ,
−17.298/−0.172 ns for write DQ and −30.036/−0.937 ns for address/bank/command.
The CPU/SDRAM transfer regression passed boardless with four reads and four writes
overlapping refresh. [Interface and edge checks](../../archive/adr/0043-copy-only-fpga.md).

## Guest I/O and four-channel sequencer fit

The complete guest I/O image uses Quartus Lite 23.1std.1 fast fit on the
5CSEBA6U23I7. It occupies 34,375 of 41,910 ALMs (82%), 93 of 553 M10Ks
and 40 of 112 DSPs. The fitter reports 26,085 registers, 145 physical pins
and zero virtual pins. This leaves 7,535 ALMs before graphics.

| Fitted hierarchy | ALMs |
| --- | ---: |
| Four-channel list engine including its channels and FIFO | 14,757.8 |
| Sound including memory interface | 5,285.0 |
| CPU | 4,241.3 |
| System MMIO including disk, timers, FIFO and text | 801.8 |
| SDRAM controller | 276.0 |
| List bus arbiter | 203.8 |

The four channel implementations account for 10,726.2 ALMs within the list
engine. The separate disk sector and text stores account for 216.6 and 155.6
ALMs within the system MMIO block. Quartus attributes fractional ALMs to
hierarchies when logic shares a block. The table excludes the MiSTer framework
and several smaller hierarchies.

Quartus produced a 3,411,908-byte RBF. TimeQuest found paths for all 408 external
SDRAM checks. Read DQ setup/hold was −54.400/+1.757 ns. Write DQ setup/hold was
−19.237/−0.963 ns and address/bank/command setup/hold was −28.288/−0.624 ns.
The limiting setup path runs from SDRAM_DQ[8] into channel 3's instruction
register at the slow 100 °C corner. The image fails the external timing check.

The full-capacity Verilator test and C oracle halted on edge 13,030 with matching
bus traffic, channel status, event bits, program counters and stereo outputs.
The independent sound comparison passed 111,384 guest edges with 2,067 refresh
commands, including seven refreshes on a sample edge. Verification was boardless.

## Single-list CPU bus checkpoint

The [COPY executor](../io/cons32_single_sequencer.sv) reads v12 COPY command pairs
and their four-word descriptors. END terminates the list. The [CPU wrapper](../processor/cons32_single_cpu_port.sv)
grants one read or write on a free CPU slot. The executor holds one data word between its source
read and destination write. Software programs channel zero through the shared bus and polls
STATUS. The default MiSTer build instantiates the [CPU and COPY SoC](../processor/cons32_single_soc.sv).
Its downstream port carries one selected transaction. The channel MMIO decode and DMA write snoop are internal.
[Register map and software contract](../../archive/adr/0043-copy-only-fpga.md).

The [command dispatcher](../io/cons32_single_sequencer.sv) routes an accepted COPY operand to the
[word DMA](../io/cons32_single_dma.sv). END retires in the dispatcher. The two units share one address adder.
The earlier COPY/END profile added 567 placed ALMs and 251 registers to the CPU-only fit.
The earlier 35 ns standalone fit measured the executor and wrapper in **358 placed ALMs** (462 needed),
248 registers, zero M10Ks and zero DSPs. The comparison with the previous 1,543-ALM design
uses the same Cyclone V, seed and 35 ns clock. [Pin counts and post-fit timing](sequencer-area.md).

Run `sh fpga/test/mister-machine-test.sh build/memory-demo.c32u` for CPU-issued command lists,
`sh fpga/test/single-command-test.sh` for shared-bus MMIO and CPU arbitration, and
`sh fpga/test/list-copy-test.sh` for the C edge trace and SDRAM refresh cases.
Use `quartus_sh -t fpga/test/fit-single-sequencer.tcl build/single-list-port` with a fresh
output directory to fit the private wrapper including clock waits.

### Earlier multi-command checkpoints

#### Copper-style single-list command controller

The [Minimig Copper](https://github.com/MiSTer-devel/Minimig-AGA_MiSTer/blob/6488549b9d416e9ad18f5b485455cb59d1c94319/rtl/agnus_copper.v)
has five states, two fetch registers, a pointer that increments or reloads on DMA acknowledge,
and a masked beam-position comparator. CONS-32 now decodes the header on the first accepted
read and checks the operand on the second. The PC, LOOP count and COPY progress each have a
clock enable. WAIT observes the peripheral while the bus is busy. A single write operand
holds its value through bus stalls.

| Quartus hierarchy, ALMs needed | Software-admitted COPY baseline | Copper-style controller |
| --- | ---: | ---: |
| Controller including instruction decoder | 804.4 | 581.6 |
| Wait and reservation logic | 318.9 | 313.2 |
| STREAM ring | 126.2 | 119.2 |
| COPY and STREAM descriptor reader | 89.3 | 89.0 |
| **Sequencer hierarchy** | **1,338.8** | **1,102.9** |
| CPU bus latch, outside sequencer | 86.9 | 86.2 |
| **Standalone top including virtual I/O** | **1,855** | **1,619** |

The new controller row includes 520.1 ALMs in the parent and 61.5 in the decoder.
The wait unit includes 176.0 ALMs and four DSPs for comparing reservations across guest
clocks and audio samples. The sequencer alone is 502.9 ALMs above the 600-ALM target.
The CPU bus latch adds another 86.2. Hierarchy values use Quartus's rounded allocations.

The following counts trace each fitted controller combinational cell to its first register or
observable output. A cell reaching multiple groups appears once in the shared row. The new
column includes the pair decoder. Several cells can pack into one ALM.

| Destination | Old logic cells | New logic cells |
| --- | ---: | ---: |
| Shared across groups | 550 | 409 |
| State and bus service | 218 | 84 |
| Bus issue address | 133 | 146 |
| Operand and fault writeback | 83 | 110 |
| Stream outputs | 82 | 18 |
| Sticky events | 67 | 62 |
| PC, LOOP and COPY progress | 60 | 35 |
| Frame publication outputs | 39 | 3 |
| Instruction and wait operands | 29 | 48 |
| Descriptor only | 1 | 0 |
| **Total** | **1,262** | **915** |

At the same standalone boundary, consolidating terminal outcomes reduced the fit from
1,855 to 1,727 ALMs. Sharing PC increment/skip and list bounds brought it to 1,684.
Clearing the ring cursors on release instead of masking both 32-bit outputs brought it to
1,643. The fetch decoder, enabled registers and held write operand together brought it to
1,634. Comparing the audio phase directly brought it to 1,619. These are successive fits,
so each difference includes fitter repacking.

### Word-copy DMA reference

The [Wishbone DMA](https://github.com/Shass27/rv32i-soc/blob/309cb109d9c8b46583553c6d7538d00795f4f802/hardware/src/bus/wb_dma.v)
uses three states (idle, read and write), 32-bit source, destination and count registers,
and a one-word data register. Each completed write advances both pointers by four and
decrements the count. The standalone fit includes the CPU register interface, the local
RAM interface and the instantiated Wishbone master. The RAM itself is external to the block.

| Same device and 35 ns clock | ALMs used in placement | ALMs needed | Registers | Virtual pins |
| --- | ---: | ---: | ---: | ---: |
| Minimig Copper | 97 | 123 | 107 | 77 |
| Wishbone word-copy DMA | 176 | 300 | 234 | 301 |

Both reference fits used zero DSPs and zero M10Ks. For Wishbone, the hierarchy attributes
133.1 placed ALMs and 133 registers to the DMA and 41.9 placed ALMs and 101 registers to
the bus master. Quartus reports 151 ALMs unavailable due to virtual I/O and estimates that
denser packing could recover 29 ALMs. The worst setup and hold slack were +28.150 ns and +0.169 ns.
The 123-ALM Amiga Copper fetches register writes and wait/skip instructions. Memory-to-memory
block copies run on the separate [Agnus blitter](https://github.com/MiSTer-devel/Minimig-AGA_MiSTer/blob/MiSTer/rtl/agnus_blitter.v).

In the 1,619-ALM CONS-32 design, the accepted write increments one index shared by the source
and destination. An experiment advancing the addressed pointer on each read or write matched
all 4,724 COPY trace edges and increased the standalone fit to 1,647 ALMs. Nine registered
command enables used 1,621 ALMs. The static bases and shared index remain in the executor.

Latching four raw opcode bits plus header validity and selecting the held data register's input
with mutually exclusive enables brought the standalone fit to 1,587 ALMs (1,213 placed),
443 registers, zero M10Ks and four DSPs. The sequencer hierarchy accounts for 1,069.9 ALMs,
including 562.4 for the controller and decoder. The valid command and COPY traces match C.

Two fresh fits of this revision used the same top, seed 1, 35 ns clock and 823 virtual pins.
With COPY, Quartus placed 1,213 ALMs and 443 registers. Removing opcode 3, its transfer
phases and progress counter placed 1,168 ALMs and 402 registers. Both fits used four DSPs
and zero M10Ks. COPY therefore adds **45 placed ALMs and 41 registers** in the shared sequencer.
The standalone Wishbone DMA used 176 placed ALMs including its bus master. The CONS-32
measurement retains the descriptor reader for STREAM, the address adder and the CPU bus latch.

### Single-list area breakdown before moving COPY validation to software

Quartus assigns 1,427.4 ALMs to the sequencer hierarchy and 86.6 to the separate CPU bus latch.
The remaining standalone cost includes the virtual I/O. The integrated four-channel image above
measured 4,241.3 ALMs for its CPU hierarchy. The single-list design uses approximately one third
as many ALMs, with different placement and clock constraints.

| Part of sequencer | Fitted ALMs | What the block contains |
| --- | ---: | --- |
| Command controller and datapath | 813.6 | Instruction and operand handling, issue address, control flow, completion and fault handling |
| Waits and reservations | 311.5 | Clock/sample deadlines, late service and overlap, including 176.2 ALMs and four DSPs for spacing |
| COPY and STREAM descriptor reader | 178.4 | Address and count registers, direction, allowed ranges and length checks |
| STREAM ring control | 123.9 | Producer and consumer cursors, available-word count, refill priority and sealing |

In a diagnostic fit with the bus address mux and pair checks separately named, Quartus assigned
62.6 ALMs to forming the issue address and 107.5 to pair and timed-MOVE validation. Both are
inside the command-controller row above. The diagnostic fit totaled 1,973 ALMs.

The descriptor reader holds the two addresses, count and direction while it validates a COPY
or STREAM. The [v12 device contract](../../spec/devices/mmio-v12.md) requires full-range validation
before the first COPY data beat. A measurement that disabled just the reader's range and count
errors took the reader from 178.4 ALMs and 95 registers to 29.6 ALMs and 75 registers. The full fit
fell from 1,971 to 1,812 ALMs after repacking. That experiment changes the fault behavior.

STREAM reads packed stereo words from a circular buffer in guest RAM into the sound FIFO.
The CPU writes samples before publishing the tail. Each successful read advances the head.
A finite clip has a known final count. A continuous producer can reuse consumed slots until FINISH.

Four experimental fits on the same boundary changed one capability at a time. Their savings are
relative to 1,971 ALMs. Each row has independent fitter packing and the savings cannot be added.

| Experimental change | ALMs | Saved | Observed software use |
| --- | ---: | ---: | --- |
| Omit counted LOOP | 1,905 | 66 | [Console switch kernel test](../../kernel/test/console_switch_job_test.c) uses a counted list loop |
| Support finite STREAM clips only | 1,893 | 78 | [LIBSND](../../system/libsnd/seq_stream.c) submits finite clips |
| Omit STREAM | 1,758 | 213 | Removes PCM refill used by LIBSND and the [A/V benchmark](../../tests/benchmarks/sequencer-av.c) |
| Omit COPY | 1,881 | 90 | [LIBGFX](../../system/libgfx/prepared.c) uses it to upload prepared graphics |

The working RTL retains all nine base commands and both streaming modes. Software admission
saved 93 ALMs at the previous boundary and 116 ALMs including removal of 52 virtual inputs.
The software-admission checkpoint used 1,338.8 sequencer ALMs, including 89.3 ALMs for descriptor storage
and STREAM validation. COPY receives the aligned addresses and word count from the admitted
descriptor. See [ADR 0042](../../archive/adr/0042-software-admitted-copy.md).

### Software concurrency

Robo Maze's [audio regression](../../tests/integration/robo_maze_audio.py) checks that a
tracker sample-batch list and a synth-bass list both make progress. The base-command checkpoint
can run the bass list. The tracker needs the optional sample-batch extension for that accelerated
path. In the [combined audio/video benchmark](../../tests/benchmarks/sequencer-av.c), the
stream and the graphics stage occupied two list contexts on 15,999,968 sampled edges across
60 frames. No sample had three or four active contexts. The run completed 44,100 PCM reads and 19,680 stage writes. The packaged kernel defaults to CPU
copies for disk and console under its [sequencer policy](../../kernel/seq_policy.c).

The FPGA expansion target is two independently waiting lists sharing one decoder, transfer datapath,
and CPU bus latch. Bulk synchronous transfers stay on the CPU. Two contexts cover those observed
overlaps. The [three-job regression](../../tests/components/cpu_list_console_test.c)
overlaps PCM, disk and console. The [four-list arbiter test](../test/list_bus_machine.c)
starts four independent JUMP lists. The kernel currently allocates four channel banks and
encodes the bank in the low two handle bits. A two-context target needs a matching admission
limit or four logical contexts sharing the transfer hardware.

## Shared PCM stepper fit

With the same 5CSEBA6U23I7, standard fitter and clock constraints, the CPU,
SDRAM and sound image dropped from 23,436 to 19,853 ALMs after sharing the
eight-channel PCM stepper. That saved 3,583 whole-machine ALMs (15.3%).
The fitter reported 22,730 registers, 84 M10Ks, 36 DSPs, 145 physical pins and
zero virtual pins for the shared design. The fitted audio hierarchy used
6,741.2 ALMs, including 1,317.4 for the shared PCM channels. The subsequent
guest I/O and sequencer additions use a separate build.

TimeQuest found paths for all 408 external checks on the shared-stepper image.
Worst read setup/hold was −36.350/+0.426 ns. Write DQ was −15.746/−0.503 ns
and address/bank/command was −26.307/−0.699 ns. The worst setup/hold paths
ending in the shared PCM registers were −26.751/+0.172 ns. The image fails
post-fit timing at the target clocks.

## CPU, SDRAM and sound fit

Quartus Prime Lite 23.1std.1 build 993 assembled both images for the
5CSEBA6U23I7. These are whole-machine figures. Both builds used 145 physical
pins and zero virtual pins.

| Image | ALMs of 41,910 | M10Ks of 553 | DSPs of 112 |
| --- | ---: | ---: | ---: |
| CPU and SDRAM, standard fit | 12,806 | 83 | 35 |
| CPU, SDRAM and sound, standard fit | 23,436 | 84 | 36 |
| CPU, SDRAM and sound, fast fit | 20,377 | 84 | 36 |

The standard fit attributed about 9,734 ALMs to the sound hierarchy,
including about 3,019 for its memory interface and 566 for the mixer.
Each of the eight sample lanes used roughly 510–545 ALMs for segment
staging, validation, position, rate and loop handling.
[Reference-core fits and verification](../sound/README.md)

TimeQuest resolved all 408 external pin/corner checks for each sound image.
Both images fail the 128 MHz SDRAM timing requirement. Worst slacks are in ns.

| Signal group | Standard setup | Standard hold | Fast setup | Fast hold |
| --- | ---: | ---: | ---: | ---: |
| Read DQ | −33.964 | +0.857 | −33.789 | +1.768 |
| Write DQ | −16.803 | −0.581 | −20.485 | +0.151 |
| Address, bank and command | −25.772 | −0.858 | −28.089 | −0.468 |

The worst standard-fit read path starts at SDRAM DQ[11] and ends at bit 22
of the CPU bus address register. Simulation verified guest access edges
through refresh and chip/word wrap, including a 12,000-edge CPU program
comparison. Timing on hardware at the target clocks remains unverified.

## CPU and SDRAM baseline at 128 MHz

Quartus Prime Lite 23.1std.1 build 993 generated a 2,708,008-byte RBF
for the 5CSEBA6U23I7. The complete MiSTer build used 12,806 of 41,910 ALMs
(31%), 83 of 553 RAM blocks and 35 of 112 DSP blocks.

TimeQuest checked 16 read pins and 35 driven pins for setup and hold at all
four 1.1 V fast and slow corners (−40 °C and 100 °C). All 408 queries found
a fitted path. The image fails timing at the requested clock rates.

| External signal group | Worst setup slack | Worst hold slack |
| --- | ---: | ---: |
| Read DQ | −31.467 ns | +1.768 ns |
| Write DQ | −14.722 ns | +0.044 ns |
| Address, bank and command | −18.400 ns | −0.076 ns |

The limiting read runs from DQ[1] through 17 levels of logic into the CPU bus
address register, bit 30. TimeQuest reports 29.716 ns of data-path delay. On
the output side, the limiting setup paths run from the CPU bus to DQ[6] and
chip select. Address bit 9 has the limiting output hold path. Setup is worst
at the slow 100 °C corner and hold at the fast −40 °C corner for all three
groups. The 128 MHz memory clock also has −13.278 ns setup slack on its
worst receiving path at slow 100 °C.

The build script keeps the RBF and returns a failing timing-check status
for negative slack or missing paths in the [SDRAM report](report-sdram.tcl).
On compact builds this includes the internal routes from cold reset to
the address registers and from the DQ input registers to the halfword
and reply registers. TimeQuest checks setup and hold at every corner.
`output_files/sdram-pins.tsv` contains the external pin results.
`output_files/sdram-paths.rpt` gives the worst paths in full, including
the two internal groups. Check the whole-board summary separately.
