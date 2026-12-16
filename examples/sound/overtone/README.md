# OVERTONE

An eight-voice instrument and original four-bar study for CONS-32 DSP revision 2.
It opens on Glass at 100 BPM. The same phrase repeats every 9.6 seconds so
you can compare the six lead sounds at the same pitch and tempo.

| Start | Lead | Listen for |
| --- | --- | --- |
| 0.0 s | Glass | Bright strike and a long, airy decay |
| 9.6 s | Tines | A soft electric piano with a seventh-harmonic transient |
| 19.2 s | Reed | A sustained nasal tone and a moving resonant filter |
| 28.8 s | Bloom | Slow attack and beating between close operator ratios |
| 38.4 s | Alloy | Inharmonic metallic partials |
| 48.0 s | Wire | A sharp pluck with a half-frequency modulator |

## Play

Type `run overtone` in the standard V2 shell or the desktop's floating shell.
Use `help demos` to see the bundled shows. OVERTONE needs DSP revision 2,
available on PP64 and the simulator's default `--graphics v2` profile.

Run `make demo-overtone` to boot directly into the instrument in the
simulator. The direct-boot disk is `build/overtone-demo.img`.

For the original PP64 MiSTer bundle, copy the contents of the bundle's `sd` folder to the SD card root.
Keep the existing `_Computer/CONS32_PP64.rbf` if it matches the supplied
checksum. The launcher and disks have separate Overtone names. Select
**CONS32-Overtone** for continuous play or **CONS32-Overtone-Shell** for a prompt.
Quitting the direct boot session restarts it. Quitting from the shell returns
to the prompt and restores the factory synth.
Use the matching 71b core and kernel for newly built ISA v7 images.

| Key | Action |
| --- | --- |
| Space | Stop the score and let the tails fade, or restart on the first chord |
| A S D F G H J K | Play the white keys from C4 to C5 |
| W E T Y U | Play the black keys |
| 1 through 6 | Select and lock a lead preset, restoring its defaults |
| M | Toggle the automatic tour |
| Left / right or [ ] | Select a control |
| Up / down or + / - | Adjust the selected control and lock the preset |
| Z X C V | Toggle FM, low-pass filter, delay and reverb respectively |
| Q or Escape | Quit |

Try **Space**, **6**, then **Z X C V**. Play **A D G J** together.
Repeat the chord after turning each stage back on. The eight controls set
attack, decay, sustain, release, modulation index, base cutoff, delay level
and reverb level. The contour shows the shape of the amplitude envelope.
The first six controls edit the lead and live keys. The last two mix the
global effects returns. Bypassing an effect leaves its history running.

Two live voices are available alongside the score. Stopping it makes the
two lead voices available to the keyboard as well. Key release closes the
gate. A four-second limit also releases notes from text-only input.

## Audio path

The guest uses the DSP frame counter for sixteenth notes of 6,615 samples.
It programs one voice per atomic libsnd batch. The DSP evaluates all four
oscillators, both envelopes and the resonant state-variable filter for each
voice every sample at 44.1 kHz. Operator 4 offsets the phase of 3. Operator 3
feeds both operator 2 and the carrier phase. Operator 2 changes the carrier
frequency. The carrier blends two interpolated wave tables. The score uses
a bass voice, three chord voices and two alternating leads.

The effects stage splits the 32,768-word delay memory by address parity.
Even words hold a filtered 300 ms echo with a second tap at 225 ms.
Odd words hold four delay lines with damped Hadamard feedback and different
left and right taps. All four lanes read the old values before writing.
The patch uses 8 × 124 voice instructions and 160 effects instructions,
plus eight handoff clocks. That leaves 120 of 1,280 clocks per sample.

## Verification

Run `make test-overtone` to exercise both disks, stereo output levels,
the tour and its wraparound, keyboard, release, controls and shutdown.
Run `build/cons32-dsp profile build/OVER.DSP` to check the schedule.

The MiSTer bundle includes two stereo recordings of the emulator's audio
output. **Overtone.wav** plays all six presets and the release tail.
**Signal-path.wav** plays the Wire chord in five four-second sections.
It starts dry and adds FM at 4 s, the filter at 8 s, delay at 12 s and
reverb at 16 s. These WAVs are listening examples. The guest synthesizes
the sound live and requires neither recording.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
