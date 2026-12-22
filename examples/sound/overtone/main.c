// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "overtone.h"

CoreContext ctx;

static AevumDeviceStatus play(void)
{
    TRY(panel_init());
    TRY(sound_start());
    for (;;) {
        while (EventAvail()) {
            uint32_t e = GetEvent(), kind = e >> 24;
            int key = e & 65535;
            if (kind == 1 && !(e & 65536) && key >= 4 && key <= 29) {
                TRY(key_up('a' + key - 4));
            } else if (kind == 1 && (e & 65536)) {
                if (key == 41) {
                    return AEVUM_DEVICE_OK;
                }
                if (key >= 79 && key <= 82) {
                    TRY(control("][-+"[key - 79]));
                }
            } else if (kind == 7) {
                if (key == 'q' || key == 'Q' || key == 3) {
                    return AEVUM_DEVICE_OK;
                }
                TRY(control(key >= 'A' && key <= 'Z' ? key + 32 : key));
            }
        }
        TRY(update());
        TRY(present());
    }
}

int main(void)
{
    AevumDeviceStatus status = core_open(CORE_640, 0, &ctx);
    if (!status) {
        status = snd_init();
        if (!status) {
            status = play();
            AevumDeviceStatus stop = snd_shutdown();
            if (!status) {
                status = stop;
            }
        }
        AevumDeviceStatus close = core_close(ctx);
        if (!status) {
            status = close;
        }
    }
    if (status) {
        Print("OVERTONE requires DSP v2 and GFX2. Error %d\n", status);
        return 1;
    }
    return 0;
}
