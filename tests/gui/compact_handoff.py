# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Run ordinary shell programs under the compact GUI and inspect the published raster."""

from pathlib import Path

from compact_bench import CLOCK, DOWN, UP, desk_shell, guest, keys, motion, pixels, send, settle


def shell(m):
    return [line for line in m.tool("console_cells", id=desk_shell(m))["lines"] if line]


def last_event(m):
    lines = m.tool("console_cells", id=1)["lines"]
    return [s for s in lines if s.startswith(("GUI lent ", "GUI returned "))][-1]


def launch(m, game):
    send(m, *keys(f"run {game}\n"))
    for _ in range(6):
        m.step(CLOCK)
        state = m.tool("video_inspect")
        if state["width"] == 640:
            break
    assert state["width"] == 640, (game, shell(m))
    # Changing mode can precede the cold load of assets. Wait for the
    # first publication before measuring audio or interacting with the demo.
    for _ in range(8):
        m.step(CLOCK)
        v = m.tool("video_inspect")["v2"]
        if v["frame_published"] > state["v2"]["frame_published"]:
            break
    assert v["frame_published"] > state["v2"]["frame_published"], (game, v)
    assert not (v["list_error"] or v["commit_refusals"] or v["upload_refusals"]), v
    event = last_event(m)
    assert event.startswith("GUI lent "), event
    return event.split()[-1]


def handoffs(m):
    settle(m, 8)
    # Leave Pixel behind the shell. Its image must survive overwritten VRAM.
    send(m, motion(56, 226), DOWN, UP)
    settle(m, 4)
    send(m, motion(238, 103), DOWN, UP, motion(967, 666))
    settle(m)

    def sample():
        return (pixels(m, 32, 208, 56, 48), pixels(m, 800, 360, 64, 64),
                pixels(m, 336, 480, 64, 64))

    before = sample()
    assert len(set(before[0])) >= 9
    # Enough transitions to exhaust the program pool if CORE handles leak.
    games = ("afterglow", "overtone", "patchbay", "liquid", "tunnel", "flux2", "duel",
             "copblit", "copblit2", "railball", "gravitas")
    for game in games:
        task = launch(m, game)
        if game == "afterglow":
            for _ in range(7):
                m.step(CLOCK)
        if game in ("afterglow", "overtone", "patchbay", "gravitas"):
            frames = m.tool("sound_measure", clocks=CLOCK // 2)["nonsilent_frames"]
            assert frames > 100, (game, frames, shell(m))
        if game == "railball":
            send(m, 0x01010028, 0x01000028)  # Enter starts play
            m.step(CLOCK)
            send(m, 0x01010029, 0x01000029)  # Escape exits
        else:
            send(m, *keys("q"))
        settle(m, 3)
        assert shell(m)[-2:] == ["exit 0", "/>"], (game, shell(m))
        assert last_event(m) == f"GUI returned {task}"
        assert sample() == before, game
    send(m, motion(687, 103), DOWN, UP)
    settle(m)
    cat = pixels(m, 336, 272, 64, 64)
    assert len(set(cat)) >= 4 and 9 in cat
    print(f"V2 raster returned to Shell and Pixel after {len(games)} full-screen claims")


def music(m):
    settle(m, 8)
    send(m, motion(55, 307), DOWN, UP)
    settle(m, 3)

    def button():
        return pixels(m, 272, 123, 16, 16)

    play = button()
    send(m, motion(297, 126), DOWN, UP)
    heard, live, seen = None, None, []
    for frame in range(1, 246):
        audio = m.tool("sound_measure", clocks=(CLOCK + 59) // 60)
        if not heard and audio["nonsilent_frames"]:
            heard = frame
        if not live and button() != play:
            live = frame
        # The next step header must reach scanout in order, including the bar change.
        x = 320 + len(seen) % 16 * 26
        if pixels(m, x, 224, 1, 1) == bytes([11]):
            seen.append(frame)
        if len(seen) == 32:
            break
    # live and seen[0] move with the phase of other tasks' wakes: starting this check 0.1M to 1M
    # clocks later on unchanged main gave 6 to 10 for each (perf-log.md, "TERM while the display
    # is lent").
    assert heard and heard <= 2 and live and live <= 10, (heard, live)
    assert len(seen) == 32 and seen[0] <= 10 and seen[16] <= 142, seen
    assert max(b - a for a, b in zip(seen, seen[1:])) <= 22, seen
    send(m, motion(349, 126), DOWN, UP)
    settle(m)
    assert button() == play
    assert all(pixels(m, 320 + j * 26, 224, 1, 1) != bytes([11]) for j in range(16))
    assert not m.tool("sound_measure", clocks=CLOCK // 4)["nonsilent_frames"]
    print(f"Compact Music first sound {heard}, LIVE {live}, head {seen[0]}, second bar {seen[16]}, 32/32 steps")


if __name__ == "__main__":
    for check in (handoffs, music):
        with guest(Path("build")) as machine:
            check(machine)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
