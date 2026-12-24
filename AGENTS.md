<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# ÆVUM

ÆVUM, formerly CONS-32, is a 32-bit workstation built as a C17 model, a simulator and an FPGA core. Start with [README.md](README.md).

Write ÆVUM in prose and `AEVUM` in code and guest strings, because the guest font has no Æ glyph. Identifiers, files and tools use `aevum`, `AEVUM_` and `Aevum`. The kernel image marker `CONS32:MMU:USER1` and the `C32x` magic words are on-disk constants and keep their names. To bring in a branch made before the rename, first run `git fetch origin pull/112/head` and merge `690eb02e`, the commit before the rename, into it. Then run `sh scripts/rename-aevum.sh`, commit, and merge as usual. Skipping the first merge conflicts in dozens of files.

## Read before changing anything

Read the `docs/` folder before you plan or edit, and read the parts of `spec/` that cover the area you touch.

- [docs/coding-standard.md](docs/coding-standard.md) is mandatory before writing code. It sets formatting, naming and the file and function size limits.
- [docs/hardware/](docs/hardware/README.md) explains the machine as it is now, with SVG diagrams in `docs/diagrams/`. Update the page for a part when you change that part.
- [docs/software/](docs/software/README.md) explains the kernel, the kernel API, the libraries, the languages, the programs and the host toolchain as they are now. Update the matching page when you change one of them; `kernel-api.md` must list every export in `kernel/exports.c`.
- [docs/guide/](docs/guide/README.md) holds the how-to guides: building, the desktop, BASIC, Lisp, games, the compiler options, debugging and MCP. Put instructions there, not in the README.
- [docs/decisions.md](docs/decisions.md) lists the design decisions that hold today and why. Do not reverse one without updating its entry in the same change. Its ADR index maps the ADR numbers that code comments cite. Record a new decision as an entry there. If the full reasoning is worth keeping, put an ADR in `archive/adr/` with an unused number and add it to the index. Do not recreate `docs/adr/`.
- [docs/provenance/sources.md](docs/provenance/sources.md) governs outside code. Record its exact source and licensing terms before incorporating any.
- [docs/fpga-and-verification.md](docs/fpga-and-verification.md) gives the hardware roadmap.
- [archive/](archive/README.md) holds history: old ADRs, research, agent plans and designs, and MiSTer build logs. It explains how the design got here. It does not describe the current system, so do not plan from it, and write no new documents there except numbered ADRs and measurement logs such as `archive/research/perf-log.md`.
- [spec/](spec/README.md) defines observable instruction, timing, ABI, image and snapshot semantics. Its README names the current version in each area. Update it when you add a version.

## Rules

- Write the hardware reference model in C17 using explicit fixed-width state and deterministic clock transitions.
- Write ÆVUM software in C or HolyC32 (ADR 0010). The compiler in `compiler/` is a strict C99 subset with no floating point, no `long long` and no VLAs, and it reaches the host only through `compiler/sys.h`.
- Keep machine control and host transports in Odin behind the versioned C ABI. Keep protocol details out of hardware code.
- Keep files and routines small and single-purpose. When a file or routine nears its limit, split it along its responsibilities instead of growing it. Never satisfy `make check` by cramming code. It also fails on broken Markdown links, headings that do not exist and local machine paths.
- Update the specification and tests when observable instruction or timing semantics change.
- Run `make test` from the repository root before every commit, and `make test-desktop` when desktop code changed. `make test` runs `make check` first and only the suites under 60 seconds. Run `make test-all` once before a branch is offered for merge: it adds `make test-slow` and `make test-desktop`. Both limit themselves to `TEST_JOBS=4` jobs, so do not raise the limit unless asked. Tests run on `--graphics v2`, the display that the FPGA has: never on the obsolete `emulator_1` or `emulator_2`, and never by comparing V2 with them. Measurements belong in `bench-*` targets, not in tests. Run `make test-selfhost` only when asked.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
