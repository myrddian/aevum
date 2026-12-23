<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# ÆVUM

![The ÆVUM desktop, with a shell and a Logo drawing in windows over a sunset wallpaper](docs/screenshots/desktop.png)

ÆVUM is a 32-bit workstation that never existed, built so that it could have. Its machine, the ÆVUM 32, has a CPU with writable microcode, a graphics processor, a sound chip with a programmable synthesizer, and a multitasking operating system with a window desktop. It runs in a simulator on macOS, Linux and Windows, and on real hardware as a MiSTer FPGA core.

The system on it is its own: C and HolyC32 compiled on the machine, a live compiled Lisp, BASIC, Logo, editors, a sprite and music studio, a game studio and demos. People and agents share one running machine, because the simulator also speaks MCP.

The project was called CONS-32 until December 2026. The old name survives only in the on-disk marker of a protected kernel image and in the names of MiSTer files built before then.

## Screenshots

These frames, and the desktop above, are the machine's own output, captured from the simulator.

| | |
| --- | --- |
| ![The Lisp Listener evaluating a factorial function](docs/screenshots/lisp.png) | ![The CREATE game studio with a C game open in its editor](docs/screenshots/create.png) |
| [Lisp](docs/guide/lisp.md), compiled as you type it | CREATE, the [game studio](docs/guide/desktop.md#applications), with a game in C |
| ![The Afterglow demo: a pixel-art city at sunset](docs/screenshots/afterglow.png) | ![The Gravitas demo: two star clusters colliding](docs/screenshots/gravitas.png) |
| The Afterglow [demo](docs/guide/games-and-demos.md#demos) | Gravitas, a simulation of 128 bodies |

## The machine in brief

![The ÆVUM 32: CPU, bus controller, memory, graphics, I/O adapter, sound and system devices](docs/diagrams/machine.svg)

| Part | What it is |
| --- | --- |
| CPU | A tagged stack machine in writable microcode, with 64 operand registers, caches and an MMU |
| Memory | 32 MiB of main RAM, 16 MiB of video RAM and 4 MiB of sample RAM |
| Graphics | Command lists, a four-lane pixel processor, and 640 × 480 or 1024 × 768 in 256 colours |
| Sound | Twelve sample voices and a synthesizer DSP, at 44.1 kHz |
| Disks | A SCSI-style I/O adapter with ten targets |
| Kernel | Preemptive tasks, with each program in its own protected address space |

## Quick start

You need a C17 compiler, Odin, GNU Make, Python 3 and SDL2. [Building](docs/guide/building.md) lists the exact versions and covers Windows.

```sh
make
make run-gui
```

The desktop opens with a floating shell. Type `help` for the commands, `basic` or `run lisp` for a language, or `run afterglow` for a demo, and press Q to come back.

| Command | What it starts |
| --- | --- |
| `make run-gui` | The desktop |
| `make run-gui-v2-tiled` | The desktop in its tiled workspace |
| `make run-shell` | The text console. Type `gui` for the desktop |

These run on a throwaway copy of the disk. To keep your work, copy the disk once and boot the copy:

```sh
cp build/default.img my.img
build/aevum-desktop --disk my.img --symbols build/kernel.o build/kernel.c32n
```

To run on a MiSTer, see the [board guide](docs/hardware/mister.md#installing-on-a-mister).

## Documentation

| Read | For |
| --- | --- |
| [Guides](docs/guide/README.md) | Using it: the desktop, Lisp, BASIC, games, debugging and MCP |
| [Hardware](docs/hardware/README.md) | How the machine works, part by part, with diagrams |
| [Software](docs/software/README.md) | The kernel and its API, libraries, languages, programs and host tools |
| [Decisions](docs/decisions.md) | Why it is built this way |
| [Open gaps](docs/GAPS.md) | What the protected-mode work left open, with the board evidence |
| [Specifications](spec/) | Exact instruction, timing, ABI, image and snapshot formats |
| [Archive](archive/README.md) | History: old decision records, research, plans and measurements |

To contribute, read [AGENTS.md](AGENTS.md) and the [coding standard](docs/coding-standard.md), and run `make test` before each commit.

## License

Copyright © 2026 Enzo Reyes.

ÆVUM is licensed under the [GNU General Public License, version 3](LICENSE) or any
later version (`GPL-3.0-or-later`), except for the components listed below and material
with its own license.

The following components are licensed under the
[GNU Lesser General Public License, version 3](COPYING.LESSER) or any later version
(`LGPL-3.0-or-later`).
The LGPLv3 incorporates the terms of the GPLv3.

- [C and HolyC32 compiler and runtime (LIBC)](compiler/LICENSE.md)
- [Guest graphics library (LIBGFX)](system/libgfx/LICENSE.md)
- [Native V2 graphics library (LIBG2)](system/libg2/LICENSE.md)
- [Native V2 scene builder (LIBSCENE)](system/libscene/LICENSE.md)
- [Managed V2 scene builder (LIBSCENE v2)](system/libscene2/LICENSE.md)
- [Shared V2 graphics API (LIBGFXCORE)](system/libgfxcore/LICENSE.md)
- [Pixel program builder (LIBPP)](system/libpp/LICENSE.md)
- [CPU and PP lookup tables (LIBMATH)](system/libmath/LICENSE.md)
- [Indexed drawing (LIBDRAW)](system/libdraw/LICENSE.md)
- [Text and glyph masks (LIBTEXT)](system/libtext/LICENSE.md)
- [Guest sound library (LIBSND)](system/libsnd/LICENSE.md)
- [GUI client library (LIBGUI)](system/libgui/LICENSE.md)
- [GUI toolkit (LIBKIT)](system/libkit/LICENSE.md)
- [Object server client library (LIBOBJ)](system/libobj/LICENSE.md)

Assets and files that need to stay byte-for-byte intact carry their notices in
[REUSE.toml](REUSE.toml). See [source provenance](docs/provenance/sources.md) for
third-party material and dependencies.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
