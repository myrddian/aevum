<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Renaming CONS-32 to ÆVUM

The project was called CONS-32 inside a repository named `fantasy-os`. It is now **ÆVUM**, a 32-bit workstation, and its machine is the **ÆVUM 32**. The repository moved to [myrddian/aevum](https://github.com/myrddian/aevum) on 18 December 2026. GitHub redirects the old `fantasy-os` URLs, clones and pull request links.

## Decisions

| Item | Choice |
| --- | --- |
| Display name | ÆVUM, in Markdown and other prose |
| Machine name | ÆVUM 32 |
| Code and guest strings | `AEVUM` in ASCII, because the guest font has no Æ glyph |
| Identifier prefixes | `CONS32_` → `AEVUM_`, `Cons32` → `Aevum`, `cons32` → `aevum` |
| Tools and files | `cons32cc` → `aevumcc`, `cons32.h` → `aevum.h`, `CONS32.rbf` → `AEVUM.rbf` |
| On-disk magic words | Unchanged: `C32K`, `C32F`, `C32U`, `C32P` and the Lisp band. No image, snapshot or microcode format changes |
| Copyright notices | Unchanged |

## The sweep

Done on 22 December 2026 in [pull request 112](https://github.com/myrddian/aevum/pull/112). [scripts/rename-aevum.sh](../scripts/rename-aevum.sh) edited 2,329 files and moved 118.

These keep the old name on purpose:

- `CONS32:MMU:USER1`, the marker at the end of a protected kernel image. It is a 16-byte on-disk constant.
- MiSTer cores, launchers and bundles built before the rename, such as `CONS32_PP64.rbf`. The board records name the files as they are on the card.
- Sentences that give the old name as history.

### Bringing in an older branch

1. Run `git fetch origin pull/112/head`.
2. Merge `690eb02e`, the commit before the rename, into the branch.
3. Run `sh scripts/rename-aevum.sh` and commit.
4. Merge as usual.

### Left to do by hand

1. Rebuild the MiSTer core and install it as `_Computer/AEVUM.rbf`. Rename or copy `games/CONS32/` to `games/AEVUM/`, where the core now looks for its ROMs and disk images. This build is also the first test of the RTL change to the disk's vendor name.
2. Point MCP clients at `build/aevum-mcp`.
3. Update the description of the GitHub repository, which still says CONS-32.
4. Decide whether CONS BASIC keeps its name.

## Documentation

Done: the archive move, the [decisions page](decisions.md), the [hardware](hardware/README.md) and [software](software/README.md) pages with their diagrams, the [guides](guide/README.md), the short README, the [specification index](../spec/README.md), and the `make check` guard on links and local paths. Code comments keep their ADR numbers, which the [ADR index](decisions.md#adr-index) resolves.

### Still out of date

The pages in `docs/` follow the code. These specifications and board notes do not yet:

- `spec/abi/kernel-v1.md` puts the kernel shims at `00400000` and gives `/BIN/CC` and `/BIN/LD` 768 heap pages. The code uses `00002000` and 64 pages.
- `spec/abi/kernel-v16.md` says the default kernel boots physical. Programs run protected by default.
- `spec/abi/kernel-v19.md` and ADR 0073 are marked proposed, though both are built and on by default. Accepting them is the owner's decision.
- `spec/abi/libgfxcore-v1.md` says to compile for ISA v6. The compiler accepts only v7.
- `spec/devices/mister-compact-v2.md` describes the sound section as of build 51 and calls BL2 a simulation candidate. The board has DSP revision 2 and uses BL2.
- `spec/devices/synth-dsp-v1.md` gives 16 MHz bus timing. The board's DSP gets 1,450 or 1,452 clocks per sample.
- `spec/microarchitecture/processor-v1.md` describes the RAM-backed operand stack that ISA v7 replaced.
- `spec/microcode/format-v1.md` limits ALU codes to 13, which leaves out MULH and MULQ16.
- `spec/bus/memory-v9.md` still lists the glyph and scene memories, which the board refuses.
- `spec/tools/logo-v1.md` still describes V1 images.
- `fpga/mister/README.md` says the loader takes C32U v3, and `fpga/mister/compact-sdram.md` describes the older 64 and 128 MHz clocks. The code takes v4 and the controller runs at 96 MHz.

### Found while writing

- LIBKIT and its headers are on no disk image, so LIBKIT programs cannot be built on the machine.
- The desktop, BASIC, LIQUID and AFTERGLOW link `build/compat/libg2-driver.o`, the driver build that skips the V2 check.
- The TERM bench shows an idle desktop about 63% busy. An earlier entry in the [performance log](../archive/research/perf-log.md) says 13.3%. Nobody has looked into why.
