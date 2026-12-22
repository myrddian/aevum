/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../libgui/protocol.h"
#include "studio.h"
#include <aevum_gfx.h>
#include <aevum_snd.h>

static GuiWindow window;
static uint8_t image[WIDTH * HEIGHT];
static uint32_t voice;
static bool audio, playing;
bool standalone, session, quitting;

void silence(void)
{
    if (playing) {
        snd_voice_gate(voice, 0);
        playing = false;
    }
}

void pause_sound(bool pause)
{
    if (playing) {
        snd_voice_gate(voice, !pause);
    }
}

void sound(int pitch, bool note)
{
    if (!audio) {
        if (snd_init() || snd_voice_reserve(0, &voice)) {
            message("Sound busy. Playing quietly.");
            return;
        }
        audio = true;
    }
    SndVoiceSpec spec = {0};
    spec.control = SND_VOICE_TRIANGLE;
    spec.attack_decay = 0x14;
    spec.sustain_release = 0xa3;
    spec.volume = 160;
    spec.pan = 128;
    int result = note ? snd_voice_freq_note(pitch, &spec.frequency)
                      : snd_voice_freq_hz(pitch, &spec.frequency);
    if (result || snd_voice_configure(voice, &spec) || snd_voice_gate(voice, 1)) {
        fail("Try a different pitch.");
        return;
    }
    playing = true;
}

static const uint32_t palette[16] = {0,        0x1d2b53, 0x7e2553, 0x008751, 0xab5236, 0x5f574f,
                                     0xc2c3c7, 0xfff1e8, 0xff004d, 0xffa300, 0xffec27, 0x00e436,
                                     0x29adff, 0x83769c, 0xff77a8, 0xffccaa};

/* WORK maps both the default ink and paper to black. Use shared entries
 * for the window in that case, leaving the desktop's sixteen colours alone. */
static void window_colours(uint32_t *pixels)
{
    int32_t ink = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_DESKTOP_RGB, 7, 0, 0);
    if (ink >= 0 && ink != DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_DESKTOP_RGB, 0, 0, 0) &&
        ink != DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_DESKTOP_RGB, 1, 0, 0)) {
        return;
    }
    for (int i = 0; i < 16; i++) {
        if (AEVUM_PALETTE[240 + i] != palette[i]) {
            PaletteSet(240 + i, palette[i]);
        }
    }
    for (int i = 0; i < WIDTH * HEIGHT / 4; i++) {
        pixels[i] |= 0xf0f0f0f0u;
    }
}

static bool open_screen(void)
{
    if (gfx_open(AEVUM_GFX_BUFFERED_640, 0)) {
        return false;
    }
    for (int i = 0; i < 16; i++) {
        if (gfx_palette_set(i, palette[i])) {
            return false;
        }
    }
    for (int i = 0; i < 2; i++) {
        if (gfx_fill(0, 0, 640, 480, 1) || gfx_present(NULL)) {
            return false;
        }
    }
    ConPointer(1, 1);
    return true;
}

static int present(void)
{
    uint8_t *pixels = standalone ? image : gui_pixels(&window);
    if (!pixels) {
        return KERR_NOT_FOUND;
    }
    render(pixels);
    if (!standalone) {
        window_colours((uint32_t *)pixels);
        return gui_present(&window);
    }
    if (gfx_raster_copy(80, 16, image, WIDTH, WIDTH, HEIGHT) || gfx_present(NULL)) {
        return KERR_IO;
    }
    return 0;
}

static int poll_input(uint32_t *e)
{
    if (!standalone) {
        return gui_poll(&window, e);
    }
    if (!EventAvail()) {
        return 0;
    }
    *e = GetEvent();
    return 1;
}

static int event_loop(void)
{
    uint32_t frame = 0;
    dirty = true;
    while (!quitting) {
        uint32_t e;
        for (int i = 0; i < 64 && !quitting; i++) {
            int got = poll_input(&e);
            if (got < 0) {
                return got;
            }
            if (!got) {
                break;
            }
            input(e);
            focus_check();
        }
        tick();
        focus_check();
        autosave();
        uint32_t now = TimeMs();
        /* A window swap returns before the GUI has copied the image. Leave
         * time to receive input instead of queueing the next animation
         * frame immediately. Idle edits and interruption bypass this delay. */
        if (dirty && (!vm.depth || vm.paused || now - frame >= (standalone ? 55u : 135u))) {
            int rc = present();
            frame = TimeMs();
            if (rc && rc != KERR_BUSY) {
                return rc;
            }
            dirty = rc != 0;
        } else if (!vm.depth || vm.paused || vm.waiting || vm.delay || (motion.kind && speed < 2)) {
            TaskSleep(5);
        }
    }
    return 0;
}

int main(void)
{
    KTaskInfo task;
    const char *path = SessionPath();
    session = same(path, "/BIN/LOGO") && !TaskInfo(TaskId(), &task) && task.parent == 1;
    int service = PortFind(GUI_SERVICE);
    standalone = service == KERR_NOT_FOUND && !same(path, "/BIN/GUI");
    if (standalone) {
        if (!open_screen()) {
            gfx_close();
            aevum_puts("Logo cannot open the screen.\n");
            return 1;
        }
    } else if (gui_open(&window, "Logo", WIDTH, HEIGHT)) {
        aevum_puts("Logo needs a free desktop pane.\n");
        return 1;
    }
    select_project(false);
    new_project();
    resume_work();
    int status = event_loop();
    cancel();
    if (status) {
        if (trial) {
            if (edited_example()) { /* the window is gone, so nobody can answer a question */
                recovery();
            }
            select_project(false);
        }
        if (!checkpoint()) {
            recovery();
        }
    }
    if (audio) {
        snd_shutdown();
    }
    if (standalone) {
        ConPointer(1, 0);
        gfx_close();
    } else {
        while (gui_close(&window) == KERR_BUSY) {
            TaskSleep(10);
        }
    }
    return status && status != KERR_NOT_FOUND ? 1 : 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
