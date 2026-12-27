<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# ÆVUM 32 hardware

The ÆVUM 32 is a 32-bit workstation built around a CPU whose instruction set lives in writable microcode. It exists in two forms that run the same software: a C17 reference model, which the Odin desktop, monitor and MCP server drive, and an FPGA core for the MiSTer board (a Terasic DE10-Nano). This page gives the whole machine at a glance. Each part has its own page, listed at the end.

![Block diagram of the ÆVUM 32: the CPU talks to the central service controller, which serves the SDRAM, an interrupt controller and four peripheral slots for graphics, the I/O adapter, sound and system devices; graphics owns DDR3 VRAM and sound has a private port to its sample store](../diagrams/machine.svg)

## The machine in one page

- **CPU.** A CADR-family microcoded processor: 4,096 64-bit microwords of writable control store, a 1,024-entry dispatch table, 256 A-scratchpad words and a 32-entry micro-return stack. One microword retires per clock. The microcode defines the native instruction set, ISA v7: a stack machine with packed 16-bit instruction slots, a private 64-entry operand register file that software saves explicitly, and a return stack in RAM. Interrupts are taken only between native instructions, and memory errors become catchable traps. An MMU gives each program its own 4 GiB address space, and programs run in user mode by default. Every user instruction can be restarted after the kernel repairs a fault. See [cpu.md](cpu.md).
- **Memory.** There are two pools. The CPU pool is SDRAM: 32 MiB of main RAM, the 4 MiB sound sample store and the 128 KiB ROM image. Graphics owns 16 MiB of DDR3 VRAM, which no CPU address reaches. Data gets there only through the write-only upload window. See [memory-and-bus.md](memory-and-bus.md).
- **Bus.** On the board, the central service controller (CSC) is the bus. It decodes every physical address, keeps an 8 KiB write-through RAM cache shared by the CPU and two list (DMA) engines, and serves four peripheral slots. One transaction is in flight at a time, the CPU wins every tie, and every reply is registered. See [memory-and-bus.md](memory-and-bus.md).
- **Graphics V2.** The CPU never writes pixels. It writes command lists and uploads. A command processor runs the lists, a four-lane pixel processor (PP64) with a managed TRAM cache computes bands of pixels, and one indexed raster with a per-row palette Copper goes out through the MiSTer scaler. Frames flip only when complete. See [graphics.md](graphics.md).
- **Sound.** Twelve PCM sample voices and a programmable synth DSP mix into one 44.1 kHz, 16-bit stereo output. Samples live in a private store that the CPU fills through a cursor and data port, so playback never competes with CPU memory traffic. See [sound.md](sound.md).
- **Devices.** Every device has a 4 KiB page in one I/O range below the ROM. An interrupt controller gathers 11 sources into the CPU's single IRQ line. Two timers and a 64-bit timebase count 16 MHz edges of guest time. A SCSI-2-style I/O adapter serves ten disk targets with READ(10) and WRITE(10) of up to 32 blocks, and each disk carries a FAT v3 volume. Input arrives as 32-bit events in a FIFO. A refused device access changes nothing and is reported, as a count or as a trap. See [devices.md](devices.md).
- **MiSTer board.** One PLL makes every core clock. The core is built with `fpga/mister/build.ps1`, which also runs the pin, timing, audio, isolation and SDRAM checks. The disk images, input and downloads come through the board's HPS. See [mister.md](mister.md).

## Address map

| Range | What | Wait clocks (reference model) |
| --- | --- | --- |
| `00000000`–`RAM_SIZE − 1` | Main RAM, 32 MiB on MiSTer and in the V2 emulator | 1 |
| `F004B000`–`F005FFFF` | Device pages: system, interrupts, I/O adapter, sound, graphics registers | 0 |
| `F0250000` | Graphics block-RAM window | 1 |
| `F0270000` | Graphics upload window (write only) | — |
| `FFFE0000`–`FFFFFFFF` | 128 KiB ROM | 2 |

Every other address answers ERROR. VRAM, TRAM and the sample store are not on the CPU's map. These are physical addresses. A program in user mode sees only its own virtual pages, and the MMU maps each one to a RAM frame. [memory-and-bus.md](memory-and-bus.md) has the full map, and [spec/bus/memory-v9.md](../../spec/bus/memory-v9.md) is the contract.

## Clocks

| Domain | Board | Reference model |
| --- | --- | --- |
| CPU and CSC | 32 MHz | 16 MHz timing |
| Graphics and synth DSP | 64 MHz | modelled per CPU clock |
| PCM voices and mixer | 32 MHz | modelled per CPU clock |
| SDRAM controller | 96 MHz, shifted pin clock | — |
| Startup text console | 25.6 MHz | — |
| Audio output | 44.1 kHz | 44.1 kHz |

Guest time is 16 MHz on both: on the board one edge of the timebase and the timers is two CPU clocks. The board is not clock-exact with the model: the CSC's RAM cache makes memory latency vary. The model is deterministic and is the oracle for behaviour. The board RTL is the contract for V2 graphics, and throughput figures come from board or RTL measurements. See [Decisions: the hardware contract is the truth](../decisions.md#principles).

## Model and board

| | C17 reference model | MiSTer board |
| --- | --- | --- |
| Where | `hardware/`, driven by `simulator/` and `mcp/` | `fpga/`, built from `fpga/mister/` |
| CPU | Microcoded CPU, 16 MHz timing, with the protected profile | Split CPU at 32 MHz with instruction and data caches and an MMU |
| Bus | Fixed wait clocks per region | CSC with an 8 KiB RAM cache |
| Graphics | V2, plus compatibility profiles for old builds and differential tests | V2 only |
| Disks | Target 0 is a resident 32 MiB medium. Targets 1–9 are host files | Ten image slots in the MiSTer menu, all served by the HPS |
| Snapshots | Clock-exact, versioned | Not supported for the full machine |
| MMU | The protected profile, used by the kernel | In the split CPU, used by the kernel |

## Reading order

1. [cpu.md](cpu.md): microcode, the native instruction set, interrupts and faults.
2. [memory-and-bus.md](memory-and-bus.md): the address map, the two pools, the CSC, list engines and SDRAM.
3. [devices.md](devices.md): interrupts, timers and the timebase, capability probing, the I/O adapter and FAT v3, input.
4. [graphics.md](graphics.md): Graphics V2, PP64, TRAM and the display.
5. [sound.md](sound.md): PCM voices, the synth DSP and the mixer.
6. [mister.md](mister.md): building, clocking and installing the board core.

[docs/decisions.md](../decisions.md) explains why the hardware is shaped this way. The specifications in [spec/](../../spec) are normative; these pages explain them.

## Diagrams

| Diagram | Shows |
| --- | --- |
| [machine.svg](../diagrams/machine.svg) | The whole machine |
| [cpu-datapath.svg](../diagrams/cpu-datapath.svg) | The microcoded CPU's datapath |
| [cpu-native-instruction.svg](../diagrams/cpu-native-instruction.svg) | How one native instruction is fetched, dispatched and retired |
| [memory-map.svg](../diagrams/memory-map.svg) | The physical address map, the pools beside it and a program's virtual address space |
| [bus-csc.svg](../diagrams/bus-csc.svg) | The CSC, list engines, slots and SDRAM |
| [interrupts.svg](../diagrams/interrupts.svg) | Interrupt sources to vector 6 |
| [disk-and-fat.svg](../diagrams/disk-and-fat.svg) | An I/O adapter READ(10) and the FAT v3 layout |
| [graphics-dataflow.svg](../diagrams/graphics-dataflow.svg) | Graphics V2 from upload to HDMI |
| [pp64.svg](../diagrams/pp64.svg) | The four-lane pixel processor |
| [sound.svg](../diagrams/sound.svg) | PCM voices, the synth DSP and the mixer |
| [mister-board.svg](../diagrams/mister-board.svg) | The core on the DE10-Nano |
| [mister-clocks.svg](../diagrams/mister-clocks.svg) | The board's clock domains and crossings |

## Planned

Approved and in progress, not yet part of the finished machine:

- A five-stage CPU pipeline. The branch predictor and radix-4 divider approved with it are built ([cpu.md](cpu.md#the-board-cpu)).
- The hardware specification freezes once the SDRAM work is finished.
