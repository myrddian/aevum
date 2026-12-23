/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../libgui/protocol.h"
#include "present.h"
#include "studio.h"
#include <aevum_gfx.h>
#include <aevum_snd.h>

static GuiWindow window;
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
            if (e == GUI_EVENT_EXPOSE) {
                present_all();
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
            int rc = present(standalone ? NULL : &window);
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
