/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Only the entry task owns LIBSND. The editor blocks for the snapshot copy,
// then it can redraw or wait for the compositor without delaying the next note.
// The return path is a single word read once per UI turn.
static I32 updates;
static volatile U32 playhead;
static Bool playing;
static U32 position, preview;
static Score live;

static Bool Publish()
{
    KMessage msg = {0};
    msg.type = preview;
    preview = 0;
    return MsgSend(updates, &msg, &msg) == 0;
}

static U0 Apply(KMessage *msg)
{
    U32 mute = song.muted & ~live.muted;
    live = song;
    if (!playing && player.running) {
        score_silence(&player);
    } else if (playing && !player.running) {
        score_start(&player, &live);
    }
    for (I32 t = 0; t < TRACKS; t++) {
        if (mute & (1 << t)) {
            snd_voice_gate(player.voice[t], 0);
        }
    }
    if (msg->type == 1) {
        snd_voice_gate(audition, 0);
        listening = false;
    } else if (msg->type >= 36 && msg->type <= 95) {
        score_note(audition, &live, track, msg->type);
        listening = true;
        heard_at = TimeMs();
    }
    playhead = player.pos;
    MsgReply(msg->token, msg);
}

static U0 Editor();

static I32 Studio()
{
    if (snd_voice_reserve(TRACKS, &audition)) {
        return 1;
    }
    updates = PortCreate(NULL);
    if (updates < 0) {
        return 1;
    }
    I32 child = TaskSpawnFn(&Editor, "roll", TASK_INTERACTIVE, 4);
    if (child < 0) {
        PortClose(updates);
        return 1;
    }
    KTaskInfo info = {0};
    KMessage msg;
    while (!TaskInfo(child, &info) && info.parent == TaskId()) {
        if (!MsgReceive(updates, &msg, MSG_POLL) && msg.token) {
            if (msg.sender == child) {
                Apply(&msg);
            } else {
                MsgReply(msg.token, &msg);
            }
        }
        if (score_tick(&player, &live)) {
            playhead = player.pos;
        }
        if (listening && TimeMs() - heard_at >= 180) {
            snd_voice_gate(audition, 0);
            listening = false;
        }
        TaskSleep(10);
    }
    PortClose(updates);
    return info.parent == TaskId() && TaskWait(child) == 0 ? 0 : 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
