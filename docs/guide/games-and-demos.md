<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Games and demos

What to run on the standard disk, and how to play it. [Programs](../software/programs.md#demos-and-examples) lists where each one lives.

For drawing games with a turtle, start [Logo](logo.md) and choose **Learn**.

## Demos

**Bundled demos.** Type `help demos` at the shell prompt on the standard V2
disk or in the floating shell. Try `run afterglow`, `run liquid`, `run flux2`,
`run tunnel` or `run duel`. Press Q to return. Use `more /DEMO/README.TXT`
for the full catalogue. The FLUX renderer for the obsolete `emulator_1` profile has its own `make demo-flux-v1` target.
Run `make bench-gui-demo-rates` to measure [visible frame rates on V2 with 64 KiB input TRAM](../../archive/research/gui-demo-rates-2026-12-13.md).

Type `run gravitas` for [GRAVITAS](../../examples/graphics/gravitas/README.md) on
PP64 or the default V2 simulator. Use 1-5 to switch gravity scenes and B for telemetry.

Type `run overtone` to play [OVERTONE](../../examples/sound/overtone/README.md) on
PP64 or the default V2 simulator with DSP revision 2. Press Space to stop the
score, choose a preset with 1-6 and play the keyboard with A-K.
Type `run patchbay` for [PATCHBAY](../../examples/sound/patchbay/README.md).
Use Z to route modules, X to draw a wave and P to compile the new sound.
The standalone shell also accepts `run patchbay mouse` for pointer editing.
Type `run rotor` for [Night Rotor](../../examples/sound/README.md#night-rotor), a 96-second
theme that plays all twelve PCM voices alongside its own [DSP patch](../../examples/sound/rotor/README.md).

AFTERGLOW and LIQUID run on the minimum V2 configuration with 64 KiB of
hardware-managed input TRAM.
Run `make demo-afterglow` for [AFTERGLOW](../../examples/graphics/afterglow/README.md),
a three-minute V2 production with nine scenes driven by the audio playback cursor.
Use the number keys to jump between scenes.
Run `make demo-liquid` for [LIQUID](../../examples/graphics/liquid/README.md), a moving
refractive lens over a skyline with PP water ripples and Display Copper gradients.
Run `make bench-afterglow bench-liquid` to check publication cadence at 60 Hz.

## Sound programs

Start either demo directly in the desktop.

```sh
make demo-copper-steps
make demo-synth
```

Copper Steps loops until you press Ctrl-C. The synth demo runs for about 30 seconds. Both open
the guest shell when playback ends.

To start at the guest shell instead, build and boot the standard kernel.

```sh
make build/aevum-desktop build/kernel.c32n build/kernel.o build/shell.img
build/aevum-desktop --disk build/shell.img --symbols build/kernel.o build/kernel.c32n
```

At the guest prompt, enter `run copper` for Copper Steps or `run synth` for the synth demo.
Enter `run modplay` to choose a four- or eight-channel MOD on the disk. Ctrl-C stops foreground
playback. See the [sound programs guide](../../examples/sound/README.md) for disk import, background
playback and supported tracker effects.

## Copper and Blitter showcase

Run `make demo-copper-blitter` to launch the desktop and start the system disk's `/DEMO/COPBLIT`.
From the ÆVUM shell, enter `run copblit`. Press Q or Ctrl-C to return to the shell.

The display Copper draws the sky gradient and splits the screen at the stage. On V2
the pixel processor takes the projected face boundaries and logo offsets from row
tables. On the obsolete `emulator_1` profile the scene Copper scrolls the logo and the Blitter fills the faces.
Both paths use the same mesh and edge rounding. For the V2 wireframe version, run
`run copblit2`.

`make test-copblit-v2` checks the V2 version's frame rate and last frame. `make bench-video`
reports exact virtual edge counts and separate host timings for rendering, blitting and composition.
[Copper and Blitter design](../../archive/designs/2026-11-27-copper-blitter-design.md) ·
[Delivery graph and reviews](../../archive/plans/2026-11-27-copper-blitter-delivery.md)

## Play Railball

Run `make play-railball` from the repository root, then enter `run railball` at the guest
shell. The demo match starts automatically. Press **Enter** to lead Volt against Cinder.
Use the **arrow keys** to skate and **Space** to shoot when carrying the puck or dash without it.
Skaters build up speed, lean into turns, and skid a short distance when you release the arrows.
Skate into an opponent to body-check them. A square hit makes them stumble, and a hard
check can jar the puck loose for either team to chase. At full closing speed, a check can
knock a skater off their feet. They slide on the ice and bounce off any boards they hit before
bracing on a glove and pushing back up. The struck board flexes at the point of contact,
and the hardest impacts kick a fan of ice chips back across the rink.
Hold **Up** or **Down** to place a shot toward either post. **X** passes to a teammate
and **M** toggles sound. Press **Esc** to return to the shell. Play to seven goals or to
the end of the 90-second clock. Press **Enter** for a rematch.

The camera follows play across a 480 × 256 rink in a 320 × 192 viewport, with the
scoreboard fixed above it. On V2 the pixel processor draws the rink and
sprites directly from the original tiles at double size. The game clock follows
the 60 Hz video refresh. Each skater uses a hand-drawn 24 × 32 sprite with team colors,
helmet and armor details, and articulated limbs. The 12-frame stride bends the knees,
leans into the push, and swings the arms. A shot winds up overhead, a pass pushes off
low with both hands, and a dash starts with a crouch and lunge. Shots and passes release
the puck on their release pose. An original eight-bar breakbeat loops under play. Skaters
grunt on dashes and checks, and the crowd reacts to knockdowns and goals. An 8-bit, radio-filtered announcer
calls “three, two, one” with the rink display, then “go” on the faceoff whistle. A longer
“goal” cuts through the crowd when either team scores. The PA also counts down the final
three seconds before the buzzer. **M** mutes the full mix.
`make test-compact-games` checks V2 gameplay and frame cadence.

## Play Robo Maze

Enter `run robomaze` at the guest shell. The animated title screen offers **New Game**,
**Resume** and **Quit**. Choose with the arrows and Enter, or press **N**, **R** or **Q**.
New Game and Resume let you pick one of three save slots. Each new game picks a seed. Press **E** on the factory board to edit
the bot's system Lisp source. This pilot turns right when its forward sensor sees
a wall.

```lisp
(defun bot ()
  (if (eq (scan 1 :ahead) :wall) :right :forward))
```

Try `(scan 2 :left)` for the tile two squares to the robot’s left, or
`(scan 0 :centre)` for the tile under its wheels.

Click **Scan**, **Heading**, **Target** or **Actions** in the editor’s right sidebar for a Lisp example
and a question to try. Click a square or a direction arrow on **Scan** to see the Lisp call and its
reading on this floor. On **Heading**, click right to turn the practice robot from north to east
and watch `(heading)` change from 0 to 1. On **Target**, compare the goal before and after
tagging the relay. On **Actions**, watch a motor command move or turn the robot.
**F1** changes the topic, the arrow keys explore it, and **Tab** returns the keys to the editor.
**F4** opens the Pilot Manual in its own in-game window. Browse the Lisp reference,
look up an error and its repair, or choose one of three example robots. Click **Copy example**,
close the manual with **Esc**, then use **Ctrl-A** and **Ctrl-V** to replace the draft.
If a build fails, the editor scrolls to the source location, marks the line with **!**,
and places the cursor at the offending input. Editing the draft clears the old marker.
**F2** applies the source and pauses. Press **N** for one decision and inspect the
last scan, action and factory event. **F5** in the editor applies and runs. Tag the
relay, then ride the lift. Every floor combines twelve hand-authored rooms using the run
seed. Dispatch Bay gives the starter pilot a short delivery lane. Press **R** to retry the
current floor from the dock with your pilot and its Lisp memory. A 640 × 480 hardware tile and sprite scene sits inside the
1024 × 768 control display. The title and three floor themes pair eight-channel tracker samples with two live SID-style
voices. Raster Bloom runs at 132 BPM. Clockwork Courier, Glass Relay and Arc Furnace follow
on the factory floors. Press **M** on the board to mute or unmute the mix.
New games start with a precompiled, editable pilot. The first Apply or Save
loads the Lisp compiler if the game has not loaded it yet.
[Sound hardware and playback measurements](../../archive/research/robo-maze-sound.md)

Press **T** to evolve a sensor policy and review it in the editor. **G** starts a
seeded run. **S** saves the applied program, learned state and progress to the selected
slot. Choose **Resume** on the title screen to load it. **H** opens the Pilot Manual from the board. [Bot API and player guide](../../examples/lisp/robo-maze/guide.txt) ·
[Concept art](../../examples/lisp/robo-maze/concept.png)
