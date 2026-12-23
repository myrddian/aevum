<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Specifications

These files define what can be observed: instructions, timing, ABIs, images and snapshots. For an explanation of the system, start with [hardware](../docs/hardware/README.md) and [software](../docs/software/README.md).

**How versions work.** Most specs come in layers. A new version states what it changes and keeps everything else from the version before it. The current definition is therefore the latest file and the files it builds on, so an older version here is not dead. Where two versions disagree, the later one wins. Specs that nothing builds on any more are in [archive/spec/](../archive/spec).

## Current versions

| Area | Start here | Builds on |
| --- | --- | --- |
| Native instructions | [ISA v7](isa/native-v7.md) | [v6](isa/native-v6.md) for the packed encoding, and [v3](isa/native-v3.md) for traps |
| CPU timing | [processor v1](microarchitecture/processor-v1.md) | [native fetch v6](microarchitecture/native-fetch-v6.md) replaces its fetch section, and ISA v7 its operand stack |
| User mode and MMU | [protected profile v1](microarchitecture/protected-profile-v1.md) | ISA v7 |
| Interrupt wait | [WAITIRQ](microarchitecture/interrupt-wait.md) | ISA v7 |
| Microcode image | [C32U v4](microcode/format-v4.md) | [format v1](microcode/format-v1.md) for the microword |
| Memory map and bus | [memory v9](bus/memory-v9.md) | [v8](bus/memory-v8.md) and earlier |
| Devices | [peripherals v15](devices/mmio-v15.md), the I/O adapter | [v14](devices/mmio-v14.md) for graphics, [v12](devices/mmio-v12.md) for the sequencer, and earlier for the rest |
| The board's V2 profile | [compact V2](devices/mister-compact-v2.md) | Peripherals v12 and v14 |
| Synthesizer DSP | [revision 2](devices/synth-dsp-v2.md) | [Device](devices/synth-dsp-v1.md), [instructions](isa/synth-dsp-v1.md) and [program image](abi/synth-dsp-v1.md) v1 |
| Graphics commands | [command lists v1](graphics/command-list-v1.md) | |
| Pixel processor | [compute extension](graphics/pp-compute.md) | [base instructions v1](graphics/pixel-processor-v1.md) |
| Kernel interface | [kernel v20](abi/kernel-v20.md) | [v19](abi/kernel-v19.md) down to [v1](abi/kernel-v1.md) |
| Calling convention | [C calling v7](abi/c-calling-v7.md) | [v1](abi/c-calling-v1.md) for types and frames |
| Program and object files | [ELF v1](abi/elf-v1.md) | [Packed native contract](abi/packed-native-v6.md) |
| Host interface | [C/Odin v23](abi/c-odin-v23.md) | [v22](abi/c-odin-v22.md) and earlier |
| Snapshots | [format v21](snapshots/format-v21.md), or [v22](snapshots/format-v22.md) for a protected machine | [v20](snapshots/format-v20.md) and [v19](snapshots/format-v19.md) |
| Disk format | [FAT v3](disk/fat-v3.md) | [v2](disk/fat-v2.md) and [v1](disk/fat-v1.md) |

The [kernel API page](../docs/software/kernel-api.md) gathers every kernel call from all twenty versions into one list, and [devices](../docs/hardware/devices.md) does the same for the registers.

## Libraries, languages and tools

| Area | Files |
| --- | --- |
| Graphics | [LIBGFX v3](abi/libgfx-v3.md), its [frames](abi/libgfx-v3-frames.md), [LIBG2](abi/libg2-v1.md), its [driver](abi/libg2-driver-v1.md), [LIBGFXCORE](abi/libgfxcore-v1.md), its [pixel programs](abi/libgfxcore-pp-v1.md), [LIBSCENE](abi/libscene-v1.md) and [LIBSCENE v2](abi/libscene-v2.md), which are two separate libraries, [LIBDRAW](abi/libdraw-v1.md), [LIBTEXT](abi/libtext-v1.md), [LIBPP](abi/libpp-v1.md) and [LIBMATH](abi/libmath-v1.md) |
| Sound and windows | [LIBSND](abi/libsnd-v1.md) and [LIBGUI with LIBKIT](abi/libgui-v1.md) |
| Object classes | [Objects v1](abi/objects-v1.md), the object server and LIBOBJ |
| Languages | [C builtins](lang/c-builtins-v1.md), [HolyC32](lang/holyc32-v1.md), [Lisp](lang/lisp-v1.md), its [compiler](lisp/compiler-v1.md) and [saved worlds](lisp/band-v1.md), [BASIC](lang/basic-v1.md) and [Logo](lang/logo-v1.md) |
| Programs | [make](tools/make-v1.md), [CREATE](tools/create-v1.md), [Logo](tools/logo-v1.md), [MUSIC](tools/music-v1.md), [PIXEL](tools/pixel-v1.md) and the [workbench tools](tools/workbench-v1.md) |
| MCP and profiling | [Guest workspace](abi/workspace-v1.md) and [graphics profile](abi/gfx-profile-v1.md) |
