<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# MUSIC piano roll and MUS1 game scores

Run `music` in the floating shell of `make run-gui` for a two-bar starter.
Saving writes `/WORK/TUNE.MUS`. The next launch opens that file. A named
file such as `music /WORK/LEVEL1.MUS` starts empty if missing. In the WORK
theme, press F10, enter `theme FRIENDLY` and click the piano roll for colour.

## Editing

Each of four tracks can sound one pitch at a time. To make a chord, put
notes on different tracks at the same step. Each step is one sixteenth note.
The selected track has thick notes. Other tracks appear as thin lines.
A note outside the two displayed octaves is still audible.

| Control | Action |
| --- | --- |
| Click the piano at left | Audition a pitch using the selected instrument |
| Drag in the grid | Draw one note over the covered steps, replacing overlapping notes |
| Right-click a step | Remove its note, including any continuation steps |
| Arrows, Enter, Delete | Move, write and advance, or remove the current note |
| 1–4 or track tabs | Select an instrument track |
| W, M | Cycle triangle, saw, pulse and noise, or toggle mute |
| Volume buttons | Set the track level from 0 to 15 |
| Comma, period | Shift the visible keyboard down or up one octave |
| Space, Stop | Toggle playback from the start, or stop |
| Minus, plus | Set tempo from 40 to 240 BPM in increments of five |
| Bar buttons | Select a bar and stop playback, extending the song if necessary |
| [ and ] | Shorten or extend the loop. Inactive bars retain their notes |
| C, X, V | Copy, cut or paste the selected track's entire current bar |
| Z, Y | Undo or redo, with 16 steps of history |
| S, Q | Save or quit. A second Q discards unsaved edits |

The [session clipboard](../abi/libgui-v1.md#session-clipboard) carries
`NOTE` (0x4E4F5445), 16 step bytes for the track, plus text such as
`C4 - . G#4` for other applications. Pasting uses the binary representation
and keeps the destination track's instrument and volume. Save before closing
a window from the GUI command line. The standard run target uses a volatile disk.

## Playback in a game

From either shell, run `music -play /WORK/TUNE.MUS` and press Q to stop.
For an in-game loop, save the starter and compile the included example
inside CONS-32.

```text
cc -I /DEMO -o /WORK/LOOP.O /DEMO/LOOP.C
ld -o /WORK/LOOP /WORK/LOOP.O /SYS/LIB/LIBSND.O
/WORK/LOOP
```

[LOOP.C](../../examples/gui/loop.c) uses the same [SCORE.H](../../system/music/score.h)
as the editor. Call `score_load` into a fresh Score, initialise [LIBSND](../abi/libsnd-v1.md),
then call `score_reserve` and `score_start`. Run `score_tick` on every game
frame in that same entry task. The player reserves voices 0–3. Silence
closes the gates and keeps the reservations until shutdown. Other programs
can claim the sound device after the owner exits.

The editor's entry task owns the voices and services the clock independently
of its GUI task. It takes a snapshot of the shared score during a synchronous
message and reports the current step through one word. Voice 4 previews
edits for 180 ms. Playback uses the kernel's millisecond clock with a
10 ms tick and carries fractional step time across updates. The display can
skip playhead positions during slow redraws. If a game stalls, the player
resumes on the current step, including the sounding pitch of a held note.

## File format

A MUS1 score is exactly 280 bytes. All words are unsigned little-endian.

| Offset | Field |
| --- | --- |
| 0 | Four ASCII bytes `MUS1` |
| 4 | BPM, one word in the range 40–240 |
| 8 | Active bar count, one word from 1 to 4 |
| 12 | Mute mask, one word with bits 0–3 for tracks 1–4 |
| 16 | Four waveform bytes, 0 triangle, 1 saw, 2 pulse, 3 noise |
| 20 | Four volume bytes, 0–15 |
| 24 | Four tracks of 64 bytes each, four consecutive bars per track |

A step holds zero for rest, one to continue the preceding note, or a
MIDI pitch from 36 to 95 (C2 through B6). A continuation cannot open a
bar or follow a rest. The player validates inactive bars as well. No audio
samples or platform pointers are stored.

Run `make test-music` to check the roll, audible output, timing, clipboard,
file bytes, reload and playback on both graphics devices.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
