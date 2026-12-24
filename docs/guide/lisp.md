<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Working in Lisp

How to use the Lisp REPL, EMACS, the media modules and saved worlds. [Languages](../software/languages.md#lisp) describes the language.

## Start the Lisp REPL

From the repository root, build the kernel and open the ÆVUM desktop.

```sh
make build/aevum-desktop build/kernel.c32n build/kernel.o build/default.img
mkdir -p "$HOME/.aevum"
test -e "$HOME/.aevum/work.img" || cp build/default.img "$HOME/.aevum/work.img"
build/aevum-desktop --disk "$HOME/.aevum/work.img" --symbols build/kernel.o build/kernel.c32n
```

In the desktop window, type this at the guest `/>` prompt to open the native REPL.

```text
run lisp
```

The system image includes the compiler, prelude, and conditions caches built from this checkout.
At `LISP>`, enter `(+ 20 22)` to get `42`. Type `:quit` to return to the guest shell.
Use `run lisp --seed` for compiler bootstrap and maintenance.

Run a Lisp program with `/WORK/APP.LSP ARG` or `lisp /WORK/APP.LSP ARG`.
Lisp compiles the source to native code before running it in a fresh world. Later runs reuse
the compiled module while the source and toolchain versions match. The program receives its
path and arguments in `*ARGV*` and exits back to the shell. Use `--repl SOURCE...` to load
startup files and stay at a bootstrap REPL.

Load a project with `:load /WORK/CHECK.LSP`. Use `:describe NAME` to inspect a symbol
and `:find-definition NAME` to locate the definition installed in this REPL. An edited
source file is marked stale until you reload the definition.

From the guest shell, `run lisp --batch /WORK/CHECK.LSP /WORK/CHECK.JSON` evaluates the
file in a fresh native Lisp world and writes a JSON result. MCP clients can upload the
source with `fs.write` and retrieve the report with `fs.read`. The report includes the
source version so the client can check that it ran the intended revision.

## Edit with Emacs

At the guest shell, run `emacs /WORK/NOTES.LSP`, or `emacs` for a scratch buffer.
Type normally, press **Ctrl-x Ctrl-s** to save and **Ctrl-x Ctrl-c** to exit.
**Ctrl-x Ctrl-f** visits another file and **Ctrl-x b** switches between open buffers.
**Ctrl-Space** sets the mark, **Ctrl-w** cuts the region and **Ctrl-y** yanks it.
**Ctrl-s** searches as you type. The guest command `help emacs` lists the bindings.

The editor runs native ÆVUM Lisp. Press **Esc :**, type `(+ 20 22)` and press
**Enter** to see `42` in the echo area. To bind Ctrl-t to a new command for the
session, evaluate each of these forms there. Press Ctrl-t to insert the greeting.

```lisp
(defun greet () (em-insert "Hello from Lisp"))
(setf (gethash 20 *em-map*) 'greet)
```

The editable source is on the system disk at `/LISP/EMACS.LSP`. From the native
Lisp REPL, use `:load /LISP/EMACS.LSP` and `(emacs "/WORK/NOTES.LSP")` to run
the source in that world. The shell command loads the precompiled editor module.

## Lisp demos on the system disk

At the guest shell, use `run robolisp` for [Robo-Soccer](../../examples/lisp/robo-soccer/README.md),
or `run maze` for the [native Lisp demo menu](../../examples/lisp/README.md). The menu includes
text maze evolution, first-person 3D, Star Seeker sprites and music, and a concurrent
graphics and sound demo. Star Seeker needs the scene compositor of the obsolete `emulator_1` and
`emulator_2` profiles, so it does not start on V2. `run more /DEMO/README.TXT` lists the bundled demos.

## Lisp graphics and sound

Choose option 4 in the `run maze` menu. One native Lisp worker animates the raster while
another plays the included MOD with a resident sample effect. The REPL remains available
while they run. Enter `(av-stop)` to close both sessions, then `:quit` to return to the shell.

The demo opens a buffered 640 × 480 raster, which covers the prompt until it closes. A program can
select the default buffered 1024 × 768 raster with `(device-call :gfx-open 0 0)`.
The system disk installs packed LIBC, LIBGFX and LIBSND objects. Guest C and HolyC32 programs
compile with `run CC` and pass the device libraries they use to `run LD`.
[Graphics ABI](../../spec/abi/libgfx-v1.md) · [Graphics panes](../../spec/abi/libgfx-v2.md) · [Sound ABI](../../spec/abi/libsnd-v1.md)

LIBSND's synth clip catalog builds reusable arpeggios, vibrato, pitch and pulse
sweeps, tremolo, and tone-to-noise effects for one voice. The library schedules
the clip and delegates eligible writes to the sequencer. [Synth clip guide](../../archive/research/libsnd-sid-effects.md)

[Typed Lisp device calls](../../spec/abi/lisp-devices-v1.md)

## Use the Lisp graphics and sound modules

Enter `run lisp` at the guest shell. Load the two source modules at the native Lisp prompt.

```text
:load /LISP/GFX.LSP
:load /LISP/SND.LSP
```

Loading compiles and installs the definitions. Open a session when the program is ready to use its device.

```lisp
(gfx-open :buffered-640)
(gfx-palette-set 12 16711680)
(gfx-fill 24 176 96 48 12)
(gfx-present)
(gfx-close)
```

`(gfx-open)` selects the buffered 1024 × 768 raster. Use `gfx-with-session` with a thunk
when the display should close on return or unwind. Bitmaps use `gfx-make-bitmap`,
`gfx-upload-bitmap`, `gfx-blit`, and `gfx-free-bitmap`.

For sound, the process that opens the session also services its deadlines. Call `snd-service`
from that process after starting music or queueing effects. A separate process can draw or use
the REPL. `snd-with-session` closes the session and releases its resources on return or unwind.
Enter each of these forms on its own line to play a MOD for 120 service steps.

```lisp
(snd-open)
(snd-load-music "/MUSIC/TEST.MOD")
(snd-play-music)
(dotimes (i 120) (snd-service))
(snd-close)
```

Use `snd-upload-pcm` with an in-memory byte vector and `snd-play-sample` or `snd-queue-sample`
for effects. Use `snd-queue-sample-clip` with `snd-sample-event` to automate sample pitch,
volume, pan and retriggers. Join media workers and clear resource handles before saving a Lisp band.
[Module contracts](../../spec/abi/lisp-media-v1.md)

## Native Lisp and saved worlds

At the guest `/>` prompt, type `run lisp` for the native Lisp world. The first run on a fresh
disk can rebuild the compiler and libraries inside ÆVUM. Reopen the same work image to reuse
the compiler or resume a saved world.

Try `(car 5)` to see the logical frames and available restarts. At `DEBUG>`, type
`USE-VALUE (42)` to supply a cons or `ABORT` to return to the top-level prompt.
`(/ 84 0)` also offers `USE-VALUE`, such as `USE-VALUE 2`. Named restarts take an optional
argument list. Batch probes may start Lisp with `--no-debugger` to report errors directly.

The REPL accepts UTF-8 source and uses the guest's console font for display.
`make test-lisp` exercises the interpreter, collector, seed compilation to native code
and conditions through MCP. `make test-lisp-conditions` checks the debugger, real guarded
native divide recovery, and fixed-point samples.
`make test-lisp-desktop` verifies native Lisp and warm boot in SDL. The full guest compiler rebuild
and desktop cycle run on demand through `make test-lisp-desktop-rebuild`.
[Implementation plan](../../archive/plans/2026-11-27-lisp-world.md) ·
[Verification commands and measurements](../../archive/plans/2026-11-27-lisp-world-verification.md)
