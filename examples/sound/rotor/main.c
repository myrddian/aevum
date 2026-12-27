// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "rotor.h"

static bool quit(void)
{
    while (EventAvail()) {
        uint32_t event = GetEvent(), key = event & 65535;
        if (event >> 24 == 7 && (key == 'q' || key == 'Q' || key == 27 || key == 3)) {
            return true;
        }
    }
    return false;
}

/* The DSP frame counter is the transport, so late work never moves the beat. */
static AevumDeviceStatus play(const char *bank)
{
    static const char *const names[PARTS] = {
        "Intro", "Groove", "First theme", "Break", "First theme in harmony", "Second theme",
        "Build", "Up a tone", "Second theme in harmony", "Coda"
    };
    uint32_t next, latest = 0, total = 0;
    int shown = -1, tick = 0, worst = 0;

    TRY(pcm_load(bank));
    TRY(synth_start());
    TRY(snd_set_master(160, 160));
    Print("NIGHT ROTOR  150 BPM  12 PCM + 8 DSP voices, 24 oscillators  Q quits\n");
    next = *AEVUM_DSP_FRAME + STEP;
    while (tick < BARS * 32 + 24) {
        uint32_t now = *AEVUM_DSP_FRAME;
        if ((*AEVUM_DSP_STATUS & DSP_STATE) != DSP_RUNNING) {
            return AEVUM_DEVICE_LOST;
        }
        TRY(synth_expire(now));
        if (quit()) {
            break;
        }
        if ((int32_t)(now - next) < 0) {
            continue;
        }
        int step = tick / 2;
        if (tick == 0) {
            TRY(synth_beat());
        }
        if (step < BARS * 16) {
            if (!(tick & 1)) {
                TRY(score_step(step, next));
            }
            flight_tick(tick);
            pcm_tick();
            uint32_t spent = *AEVUM_DSP_FRAME - next;
            total += spent;
            if (spent > latest) {
                latest = spent;
                worst = step;
            }
            if (section(step / 16) != shown) {
                shown = section(step / 16);
                Print("  %s\n", names[shown]);
            }
        }
        next += TICK;
        tick++;
    }
    Print("Work per tick of %d frames: slowest %d at step %d, mean %d\n", TICK, latest, worst,
          total / (tick ? tick : 1));
    return AEVUM_DEVICE_OK;
}

/* An argument names another sample bank, such as one uploaded to /WORK. */
int main(int argc, char **argv)
{
    AevumDeviceStatus status = snd_init();
    if (!status) {
        status = play(argc > 1 ? argv[1] : "/DEMO/ROTOR.PCM");
        pcm_quiet();
        AevumDeviceStatus stop = snd_shutdown();
        status = status ? status : stop;
    }
    if (status) {
        Print("ROTOR needs the V2 sound device and /DEMO/ROTOR.DSP. Error %d\n", status);
        return 1;
    }
    return 0;
}
