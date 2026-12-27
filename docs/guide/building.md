<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Building ÆVUM

How to build the host tools, the kernel and the disk images on Unix and on Windows. [Host toolchain](../software/toolchain.md) explains what the build produces.

## Unix builds

The reference configuration is macOS arm64 with Xcode 27.2 (27B52), Apple Clang 21.0.0 (clang-2100.4.1.1), Odin `dev-2026-06:285f6d87b` and GNU Make 3.81. Protocol tests use jq 1.7.1. Compatible toolchains can be selected with `CC`, `AR` and `ODIN`. The desktop target also needs `sdl2-config` and a system SDL2-compatible library. The core builds without SDL2. The system disk build also uses Python 3 to generate demo art and music.

```sh
make
make desktop
make test
```

On macOS with Clang's profiling runtime, `make` builds a profile-guided CPU simulator by default.
The first build runs Robo-Soccer and the graphics panel headlessly on small training disks, then
compiles the CPU and memory model using the measured branch frequencies. Later builds reuse the
profile under `build/pgo/` until its inputs change. The guest clock stays at 16 MHz. Use
`make CPU_PGO=0` for an untrained build. Other host platforms use the ordinary optimized CPU build.
The profile merge uses `xcrun llvm-profdata`; set `LLVM_PROFDATA` to select a matching tool.
[Measurements on M1 Max and M5 Max](../../archive/research/cpu-simulation-pgo-2026-12-01.md)

`make test` runs the structure check and the per-commit suites. `make test-slow` runs the longer kernel shell, session boot, page pool and guest toolchain cases, plus the saved Lisp world tests. `make test-all` adds desktop and media checks to both suites and runs once before a branch is offered for merge. `make test` and `make test-all` run four jobs at once whatever `-j` you give them, because each keeps about one core busy. Set `TEST_JOBS` to change that, as in `make test-all TEST_JOBS=8`. Run `make test-selfhost` only when asked.

`make test-emulator-performance` measures 120 warm vblanks each of a fixed Robo-Soccer duel and the
1024 × 768 panel. It reports guest MHz and p99 host time per vblank. Run it on its own for comparable
timings. Set `AEVUM_EMULATOR_MIN_MHZ=16` to enforce the real-time throughput floor on a dedicated host.
By default the benchmark runs both workloads through LIBGFX's
compatibility driver at the [oracle sizes](../../spec/abi/libgfx-v3.md#residency-and-capacity).
It counts scene flips separately from total V2 publications and checks the panel's raster flip.
`make bench-libgfx-scenes` reports device costs for both programs, measures streamed scene
submission on two TRAM sizes and times bitmap uploads through LIBGFX.
Use `make bench-bus-idle` for the corresponding bus trace. Set `AEVUM_EMULATOR_GRAPHICS=emulator_1`
to measure the obsolete device. This scene benchmark uses `emulator_1` or `emulator_2`; V2 refuses
scene operations. The
[graphics measurements](../../archive/research/perf-log.md#graphics-v1-against-v2-benchmarks)
cover both machines and include the guest benchmarks.
[Proposed reference host and desktop criteria](../../archive/adr/0025-emulator-realtime.md)

## Windows x64

### Setup on a new PC

To run a packaged build, extract the entire ZIP and double-click
`Start Desktop.cmd`. The emulator needs no compiler. Choose the regular x64
package for a PC without AVX2.

To build from source, install PowerShell 7.3 or later and Visual Studio 2022
Build Tools with **Desktop development with C++** and a Windows SDK.
From an ordinary x64 PowerShell session at the repository root, run

```powershell
.\Build-Windows.ps1
```

The [launcher](../../Build-Windows.ps1) reuses an active x64 developer shell
or finds the Visual Studio compiler and SDK. It also recognises the
bundled Scope C++ SDK. It restores the original environment on exit.
Use `-Avx2` for an AVX2 package or `-TestOnly` to retest an existing build.
Use `-ToolsDirectory` and `-OutputDirectory` to select the tool cache and
package destination. For example, to keep both on D drive, run

```powershell
.\Build-Windows.ps1 -Avx2 -ToolsDirectory D:\aevum-tools -OutputDirectory D:\aevum-packages
```

In an **x64 Native Tools Command Prompt for VS 2022**, you can also run
`pwsh -NoProfile -File .\scripts\setup-windows.ps1 -Build` directly.

The [setup helper](../../scripts/setup-windows.ps1) downloads about 520 MB on first use.
It verifies SHA-256 checksums, extracts Clang 21.1.8, LLVM profile tools,
Odin, xPack GNU Make and BusyBox, and Python 3.12.10, and reuses them on
subsequent builds. It uses Windows curl and tar. The default cache is
`%LOCALAPPDATA%\AEVUM\tools`. Use `-ToolsDirectory` to select another parent.
It leaves the global PATH unchanged. Run without switches for tools only.

`-Avx2` requires AVX2 on the build and target PCs. It uses Clang with
`-O3 /arch:AVX2` for every C emulator source, including CPU, memory and
devices. Only the CPU and memory use profile feedback. MSVC still builds the
guest development tools and Odin builds the desktop. The AVX2 package uses
its own directory and ZIP, `build/AEVUM-Windows-x64-AVX2.zip`.

### Using existing tools

Run [the Windows build](../../scripts/build-windows.ps1) from the repository root in
PowerShell 7.3 or newer with the x64 Visual Studio C++ developer environment
loaded. Use a checkout with LF line endings. The script needs MSVC with C17
support, Windows SDK libraries, Odin with its bundled SDL2 DLL and import
library, native GNU Make for Windows, BusyBox for Windows and Python 3.
Tested with VS 2022, Odin `dev-2026-06`, GNU Make 4.4 and Python 3.12.

With `cl.exe`, `lib.exe`, `odin.exe`, `make.exe`, `busybox.exe` and `python3.exe`
on PATH, run

```powershell
pwsh -File .\scripts\build-windows.ps1
& ".\build\AEVUM Windows\Start Desktop.cmd"
```

Alternatively pass `-OdinRoot` for the directory containing `odin.exe`,
`-BuildTools` for the directory containing `make.exe` and `busybox.exe`, and
`-Python` for the full path to a standard CPython `python.exe`. Use
`-OutputDirectory` to choose a different parent for the package and ZIP.
Close any instance running from the destination before rebuilding.

For a faster simulator, pass `-LlvmRoot` with an LLVM installation containing
`bin/clang-cl.exe`, `bin/llvm-profdata.exe` and the x64 profile runtime
(tested with LLVM 21.1.8). The build trains the CPU and memory code on
Robo-Soccer and the graphics panel and recompiles it with the resulting profile.
Without this option the CPU uses MSVC. The resulting executable needs no LLVM
installation. See [Windows Robo Maze measurements](../../archive/research/windows-robo-maze.md).

The Windows launchers select SDL software rendering unless `SDL_RENDER_DRIVER`
is already set. They pass `--fast-boot` to skip pacing delays for up to 120
initial silent frames. Audio, the debugger or a halt ends this interval early.
The emulator still runs every guest clock and presents each frame. Batch runs
with `--once` ignore this option.

The script builds the desktop, kernel, `default.img` and `shell.img`, runs the desktop
unit and integration tests, and boots each image for 300 frames with dummy SDL
drivers. Use `-TestOnly` to rerun these checks. Logs and frame captures are in
`build/`. The default portable archive is `build/AEVUM-Windows-x64.zip`.

The graphical and console launchers create separate writable copies named
`gui-work.img` and `system-work.img`. Rebuilds preserve these files and exclude
them from the ZIP. To start with a newer guest disk, close the emulator and
move the corresponding work image to a backup first. Only open one instance
per work image. Unix socket attachment via `--listen` is unavailable on Windows.
