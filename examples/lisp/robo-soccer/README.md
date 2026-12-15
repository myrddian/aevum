<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# CONS-32 Robo-Soccer

A 1v1 genetic programming demo. A Lisp population breeds conditional programs for
autonomous robots. The desktop shows a live training match, charts the best
score, and displays each generation's champion tree. It then puts the final and
first-generation champions on the pitch together. Each robot runs its selected
policy against the other robot on every simulation tick. The match view
shows both source trees and the latest action chosen by each robot.

## Build and play

Build and boot the [standard system disk](../../../README.md#start-the-lisp-repl).
At the guest shell, enter `run robolisp`.

The image build compiles the trainer, demo orchestration and their initializers into
`/DEMO/LISP/ROBO.C32M`. The launcher validates and installs that module, then calls
its native Lisp entry point.

The default run uses seed 103, eight programs per generation, and two breeding
rounds. The counter updates after each candidate. The duel starts automatically
when training completes.

| Key | During training | During a match |
| --- | --- | --- |
| Space | Pause or resume | Pause or resume |
| N | Finish one generation, then pause | |
| D | Open a duel at the next checkpoint with champions available | Switch between a duel and a baseline bot |
| A / S | | Select the mint robot's generation |
| K / L | | Select the coral robot's generation |
| P | | Inspect both programs |
| E | | Expand the action and sensor primitives |
| [ / ] | | Browse primitive pages |
| 1 / 2 | | Play the first or final champion against the same baseline |
| R | | Reset to the same kickoff |
| M | Mute or restore music and cues | Mute or restore music and cues |
| Q | Return to Lisp | Return to training or Lisp |

Run `(rs-show seed population generations)` at the Lisp prompt for another run.
For text-only experiments, use `(rs-start)` then `(rs-step)` as often as desired.
Run `(rs-holdout)` to compare both champions across 18 held-out matches each.
Run `(rs-duel 0 2)` to play generation 0 against generation 2.
Run `(rs-replay 0)` for the Chaser, `(rs-replay 1)` for the Keeper, or
`(rs-replay 2)` for the Shooter.

### Native Graphics V2

For a quick match, enter `run duel` at the guest shell. DUEL plays a seeded
match with two fixed programs. For training and the full set of controls,
boot the V2 system image.

```sh
PATH="/usr/bin:$PATH" make build/cons32-desktop build/kernel.c32n build/system-v2.img
build/cons32-desktop --graphics v2 --disk build/system-v2.img --disk-volatile build/kernel.c32n
```

Enter `run /DEMO/ROBO2` at the guest shell. This launcher uses LIBG2 for
graphics and keeps the soccer primitives, trainer and music. Its embedded
Lisp omits the generic `DEVICE-CALL` bindings, which depend on LIBGFX.
Use `run robolisp` on the same disk for those bindings and the compatibility
renderer.

On compact V2, both libraries unpack the pitch tiles, robots, ball and
direction markers into a single indexed bitmap in VRAM. Each match frame
copies the pitch, applies five keyed blits in sprite priority order and
flips the raster page. The HUD uses palette entries 32 and up, leaving
entries 0–15 for the original art. The music uses the compact PCM mixer.

On the full reference machine (`--graphics v2-full`), ROBOLISP uses
`gfx_scene_submit_next` to queue a scene after the previous one starts.
On V1 it uses `gfx_scene_submit` and waits for publication. Run
`PATH="/usr/bin:$PATH" make demo-duel-v2` for the full reference DUEL
with automatic restart.

Run `PATH="/usr/bin:$PATH" make bench-duel-v2` to measure four V2 paths in order.

| Disk suffix | Library | Wait |
| --- | --- | --- |
| `-legacy` | LIBGFX with the original scene call | Publication |
| No suffix | LIBGFX with the next-scene call | Start |
| `-serial` | Native LIBG2 control | Publication |
| `-v2` | Native LIBG2 | Start |

Run `PATH="/usr/bin:$PATH" make compare-duel-v2` separately to compare both
pipelined V2 renderers with V1 at kickoff and every tick through full time.

## Simulation and evolution

The [rules plan](../../../docs/superpowers/plans/2026-11-28-robo-soccer.md)
maps the RoboCupJunior Entry 1v1 rules into the demo. Matches use two
five-second halves at 60 fixed physics ticks per second. Each candidate gets
paired starts against all three baseline bots. Win, draw, and loss score three,
one, and zero points. Goal difference and fewer tree nodes break ties.
The game uses noiseless relative observations and simplified circular bodies,
fixed-point contact physics, and a two-second stalled-ball count.

A policy is an action symbol or a Lisp list of the form
`(sensor action-if-true action-if-false)`. Each branch can be another tree.
Lisp grows the programs, selects parents by tournament, exchanges or mutates
subtrees, and preserves the best individual. Guest C encodes the
Lisp trees, evaluates their decisions, and simulates the matches. See the
[policy primitives](policy-primitives.md) for every action and predicate and the
full expansion of `CHASE`.

The backing track is an
original two-oscillator score rendered at build time and looped by LIBSND's
sample channel. Synth voices play referee cues. The sample clock keeps the score
moving while Lisp breeds, evaluates, or draws.

Run `make test-robo-soccer` for host-side fixtures that cover
kickoff, halftime, goal and wall contact, the stalled-ball reset, kick range,
the recorded score cap, and deterministic replay.

To check the compact guest, build `build/cons32-mcp`, `build/kernel.c32n` and
`build/shell.img`, then run the pitch, movement, HUD, music and exit checks.

```sh
python3 -B tests/integration/robo_soccer_compact.py build/cons32-mcp build/kernel.c32n build/shell.img
```

See the [performance profile](../../../docs/research/robo-soccer-performance.md)
for measured guest clocks, generated instructions, and CPU and compiler experiments.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
