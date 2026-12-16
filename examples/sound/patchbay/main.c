// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "bay.h"

CoreContext ctx;
Interface ui;
Patch patch;

/* Each input has one source. An output may drive any number of inputs. */
static const Patch scenes[4] = {
    {{B, NO_SRC, A, B, A, B, MIX, MIX, ENV, LOW},
     {7, 10, 6, 4, 6, 8, 8, 3},
     {0, 6, 11, 14, 16, 15, 11, 6, 0, -6, -11, -15, -16, -14, -11, -6}, 0},
    {{LFO, NO_SRC, A, RING, A, B, A, MIX, LFO, LOW},
     {1, 5, 5, 10, 3, 13, 11, 1},
     {0, 11, 14, 9, 8, 12, 9, 5, 0, -5, -9, -12, -8, -9, -14, -11}, 1},
    {{NO_SRC, A, FOLD, B, A, B, A, MIX, ENV, LOW},
     {6, 7, 9, 2, 11, 5, 6, 2},
     {0, 4, 7, 10, 13, 15, 14, 9, 0, -11, -15, -16, -14, -11, -7, -4}, 2},
    {{ENV, NO_SRC, RING, B, FOLD, B, A, MIX, LFO, LOW},
     {5, 3, 7, 9, 5, 9, 12, 5},
     {0, 5, 10, 15, 11, 7, 3, -2, -8, -14, -16, -12, -5, 0, 2, 1}, 3}
};

static int limit(int n, int lo, int hi)
{
    return n < lo ? lo : n > hi ? hi : n;
}

static void preview(void)
{
    int status = compile();
    ui.status = status ? status : EDIT;
}

static Cons32DeviceStatus move_cursor(int dx, int dy)
{
    if (ui.mode == MATRIX) {
        ui.col = (ui.col + SOURCES + dx) % SOURCES;
        ui.row = (ui.row + PORTS + dy) % PORTS;
    } else if (ui.mode == WAVEFORM) {
        ui.point = (ui.point + POINTS + dx) % POINTS;
        if (dy) {
            int *height = &patch.point[ui.point];
            *height = limit(*height - dy*2, -16, 16);
            preview();
        }
    } else {
        ui.knob = (ui.knob + KNOBS + dy) % KNOBS;
        if (dx) {
            int *value = &patch.knob[ui.knob];
            *value = limit(*value + dx, 0, 16);
            if (ui.knob == WARP) {
                preview();
            } else {
                TRY(adjust());
            }
        }
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus control(int ch)
{
    if (ch >= '1' && ch <= '4') {
        patch = scenes[ch - '1'];
        ui.status = BUILD;
    } else if (ch == 'z' || ch == 'x' || ch == 'c') {
        ui.mode = ch == 'z' ? MATRIX : ch == 'x' ? WAVEFORM : DIALS;
    } else if (ch == 'v') {
        ui.rhythm = !ui.rhythm;
    } else if (ch == ' ') {
        return transport();
    } else if (ch == 'p') {
        ui.status = BUILD;
    } else if (ch == 'r') {
        patch = active;
        ui.status = compile();
    } else if (ch == '[' || ch == ']') {
        return move_cursor(ch == '[' ? -1 : 1, 0);
    } else if (ch == '-' || ch == '=' || ch == '+') {
        return move_cursor(0, ch == '-' ? 1 : -1);
    } else if ((ch == '\n' || ch == '\r' || ch == 'b') && ui.mode == MATRIX) {
        int *source = &patch.port[ui.row];
        *source = *source == ui.col ? NO_SRC : ui.col;
        preview();
    } else {
        return manual(ch, true);
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus pointer(bool click)
{
    int x = ui.x, y = ui.y;
    if (click && y >= 58 && y < 86 && x >= 16 && x < 624) {
        return control('1' + (x-16)/154);
    }
    if (click && x >= 119 && x < 359 && y >= 148 && y < 378) {
        ui.mode = MATRIX;
        ui.col = (x-119)/30;
        ui.row = (y-148)/23;
        return control('b');
    }
    if (x >= 391 && x <= 610 && y >= 128 && y < 209) {
        ui.mode = WAVEFORM;
        ui.point = ((x-391)/13) % POINTS;
        patch.point[ui.point] = limit((168-y)/2, -16, 16);
        preview();
    } else if (x >= 480 && x < 620 && y >= 256 && y < 376) {
        ui.mode = DIALS;
        ui.knob = (y-256)/15;
        int value = limit((x-482)/8, 0, 16);
        return move_cursor(value-patch.knob[ui.knob], 0);
    } else if (click && y >= 396 && y < 420) {
        return control(x < 166 ? 'p' : x < 300 ? ' ' : 'v');
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus events(bool *quit)
{
    while (EventAvail() && ui.status != BUILD) {
        uint32_t event = GetEvent();
        int key = event & 65535;
        int kind = event >> 24;
        if (kind == 2) {
            ui.x = event & 1023;
            ui.y = (event >> 10) & 1023;
            ui.mouse = true;
            if (ui.dragging) {
                TRY(pointer(false));
            }
        } else if (kind == 3 && key == 1) {
            ui.dragging = (event & 65536) != 0;
            if (ui.dragging) {
                TRY(pointer(true));
            }
        } else if (kind == 7) {
            if (key == 'q' || key == 'Q' || key == 3) {
                *quit = true;
                break;
            }
            TRY(control(key >= 'A' && key <= 'Z' ? key+32 : key));
        } else if (kind == 1 && (event & 65536)) {
            if (key == 41) {
                *quit = true;
                break;
            }
            if (key >= 79 && key <= 82) {
                TRY(move_cursor((key == 79)-(key == 80), (key == 81)-(key == 82)));
            }
        } else if (kind == 1 && key >= 4 && key <= 29) {
            TRY(manual('a' + key - 4, false));
        }
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus play(void)
{
    bool quit = false;
    patch = scenes[0];
    ui.playing = true;
    ui.rhythm = true;
    ui.col = B;
    ui.status = BUILD;
    ui.step = -1;
    TRY(panel_open());
    TRY(prepare());
    while (!quit) {
        TRY(events(&quit));
        if (ui.status == BUILD) {
            TRY(present());
            TRY(install());
        } else {
            TRY(tick());
        }
        TRY(present());
    }
    return CONS32_DEVICE_OK;
}

int main(int argc, char **argv)
{
    Cons32DeviceStatus status = core_open(CORE_640, 0, &ctx);
    if (!status) {
        status = snd_init();
        if (!status) {
            /* The standalone shell can opt in explicitly. Leave the
             * desktop's system-console input policy alone by default. */
            bool mouse = argc == 2 && !strcmp(argv[1], "mouse");
            if (mouse) {
                ConPointer(1, 1);
            }
            status = play();
            if (mouse) {
                ConPointer(1, 0);
            }
            Cons32DeviceStatus stop = snd_shutdown();
            if (!status) {
                status = stop;
            }
        }
        Cons32DeviceStatus close = core_close(ctx);
        if (!status) {
            status = close;
        }
    }
    if (status) {
        Print("PATCHBAY requires PP64 and DSP v2. Error %d\n", status);
        return 1;
    }
    return 0;
}
