<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Night Rotor

An original 96-second action theme at 150 BPM: two melodies in G minor that return in A minor. It has
its own DSP patch and drives all twelve PCM voices directly. Every sample and wave table is synthesized
by the scripts here.

```sh
make demo-rotor
```

Q or Ctrl-C ends it, and the direct-boot session then starts it again. On the standard shell disk, enter
`run rotor`. An argument names another sample bank.

## The patch

`ROTOR.DSP` uses all 1,280 DSP clocks of every sample: 1,264 instructions and 16 clocks of handoff. It
fills 410 of the 512 program words. Check it with `build/aevum-dsp profile build/ROTOR.DSP`.

| Section | Instructions | Work in each sample |
| --- | ---: | --- |
| Eight voices | 122 each | Three oscillators, one hard synced with a swept ratio. A sine that bends their phase and is also the sub. Glide, vibrato, contour, resonant low pass, saturation and pumping |
| Control | 64 | Vibrato, a stereo phaser sweep, a pump and rotor blades locked to the beat, and a smoothed filter sweep for all voices |
| Effects | 224 | A four-stage stereo phaser, a ping-pong echo on steps two and three, a cross-coupled plate reverb, a compressor and a soft clipper |

- [voice.asm](voice.asm) is the program of one voice.
- [patch.py](patch.py) adds the wave tables and builds the control and effect streams.
- [patch.h](patch.h) numbers the parameters for both the patch and the player.
- [synth.c](synth.c) holds the tones, and the effect settings of each part.

There are no spare clocks. To add an instruction to the voice, remove eight from the control or effect
streams, or one elsewhere in the voice.

## The PCM voices

[pcm.c](pcm.c) and [flight.c](flight.c) keep changing the voices while they play:

- The two rotor loops spin up, then fly past at each new part. Their rate, level and pan follow the path,
  and the Doppler bends cancel out so that the blades stay on the beat.
- Volume ramps in the hardware swell the held brass and the reversed crash.
- Toms drop in pitch and brass falls away by sliding the rate.
- A turbine loop climbs through the build while it circles the listener.
- Each hat has its own pitch, level and place, and the plucks circle against the beat.
- The overdriven bass layer runs through the sound device's own resonant filter.

A protected program traps to the kernel on every access to a sound register. [ports.c](ports.c) therefore
writes neighbouring registers with one block move, so starting a sample takes three traps and not eight.
At the end the program prints how long each tick's work took.
