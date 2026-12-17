# PATCHBAY

A modular eight-voice instrument for PP64 and DSP revision 2. It starts
with a four-bar study in D minor. Six voices play the score, two are free
for the keyboard, and the GUS adds a separate pluck. Press **Space** to
stop the sequence and use all eight voices yourself.

## Start

Run `make demo-patchbay` in the repository or type `run patchbay` at
the standard V2 shell prompt. From the standalone shell use
`run patchbay mouse` for pointer editing. The mouse option opts the
system console into pointer events for the session. Use the keyboard
when launching from a desktop shell. The default simulator profile
(`--graphics v2`) includes the PP and programmable DSP.

For the original PP64 MiSTer bundle, copy the contents of `sd` to the card root.
Keep the existing `CONS32_PP64.rbf` if its checksum matches. Select
**CONS32-Patchbay** for direct boot or **CONS32-Patchbay-Shell** for
the prompt. The kernel restarts a direct boot session when it exits.
The shell disk returns to the prompt and restores the factory synth.
Use the matching 71b core and kernel for newly built ISA v7 images.

## First patch

1. Press **1** to start Sundial. B is plugged into A PHASE. Press
   **Z**, put the cursor over that connection and press **Enter**.
   The jack goes dark and the free clock count previews the shorter program.
2. Press **P** to apply. The same score restarts with a softer lead.
3. Press **X**. Use left and right to move between the sixteen points.
   Move a few up or down, then press **P**. The PP builds both a new
   oscillator and a matching GUS pluck. Press **V** to hear the difference
   with the pluck switched off.
4. Press **C** and select CUTOFF with up and down. Sweep it with left
   and right. The change is live. Select PP WARP, raise it and press **P**
   to hear the curve bent through itself.

## Controls

| Key | Action |
| --- | --- |
| 1 to 4 | Load a factory patch and restart the score if playing |
| Z | Routing matrix. Arrows move, Enter or B connects or disconnects |
| X | Draw oscillator A. Left/right select a point, up/down set its height |
| C | Up/down select a parameter, left/right adjust it |
| P | Compile and apply the draft. This restarts the DSP and clears its echo |
| R | Revert pending routing, shape and warp edits |
| V | Toggle the GUS arpeggio |
| Space | Stop or restart the sequence |
| A S D F G H J K | Play C4 through C5 |
| W E T Y U | Play the black keys |
| Q or Escape | Quit |

Brackets move left/right and minus/plus move down/up. A key release closes
its gate. Text-only input has a four-second note limit. Click a jack to
route, drag on the wave or sliders to edit, and click the status label to
apply. Changes live in memory until another patch is loaded or you quit.

## Signal flow

Each row takes one source. Columns can feed multiple rows. The compiler
walks back from OUTPUT and emits each reachable module once. Unused
branches consume no module slots. It rejects reachable feedback loops,
missing output and incomplete ring, fold or filter connections. Feedback
inside the stereo echo uses dedicated delay memory. An invalid draft leaves
the active DSP and transport running.

A uses the processed custom table. B is a sine with a selectable pitch
ratio. LFO is a slow sine and ENV is a decaying modulation envelope.
MIX averages its inputs. RM multiplies two signals. FLD folds a driven
signal back into range. LP is a resonant state-variable low-pass filter
with a separate cutoff input. The final gate envelope, stereo levels and
echo follow the selected output. The GUS mixes in alongside the DSP.

The PP samples the drawn wave into a 512 by 32 surface, with one cycle
per row. The warp and gain fall with the square of the remaining time.
One 16 KiB readback per patch supplies both the centred first cycle for A
and the complete signed PCM transient for the GUS. No readback is needed
while playing. The compiler checks the 512-word program capacity and
1,280-clock deadline before loading a new C32D image through libsnd.

| Patch | Character | Clocks used | Free |
| --- | --- | ---: | ---: |
| Sundial | B phase-modulates A into an envelope sweep | 692 | 588 |
| Tideline | Slow phase movement and a detuned ring modulator | 772 | 508 |
| Circuit | Folded A mixed with a phase-modulated B | 788 | 492 |
| Chimes | Fold and ring in series with a moving low-pass filter | 868 | 412 |

Run `make test-patchbay` for native shell and direct-boot tests. The
bundled recording cycles through these patches in order every 6.25 seconds.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
