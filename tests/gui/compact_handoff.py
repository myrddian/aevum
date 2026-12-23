# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Run ordinary shell programs under the compact GUI and inspect the published raster."""

from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from compact_bench import CLOCK, DOWN, UP, desk_shell, guest, keys, motion, pixels, send, settle
from machine_slots import slot

STARTS = 12
START = 600_000  # clocks between start times
WORKERS = 6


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


def music(m, delay=0):
    """Plays two bars, delay clocks after MUSIC has opened."""
    settle(m, 8)
    send(m, motion(55, 307), DOWN, UP)
    settle(m, 3)
    if delay:
        m.step(delay)

    def button():
        return pixels(m, 272, 123, 16, 16)

    play = button()
    send(m, motion(297, 126), DOWN, UP)
    heard, live, seen, last = None, None, [], None
    for frame in range(1, 601):  # only ends a check that would otherwise wait for ever
        audio = m.tool("sound_measure", clocks=(CLOCK + 59) // 60)
        if not heard and audio["nonsilent_frames"]:
            heard = frame
        if not live and button() != play:
            live = frame
        # Step headers must reach scanout in order, including the bar change: none skipped or repeated.
        lit = [j for j in range(16) if pixels(m, 320 + j * 26, 224, 1, 1) == bytes([11])]
        if lit and lit != last:
            assert lit == [len(seen) % 16], (frame, lit, seen)
            seen.append(frame)
            last = lit
        if len(seen) == 32:
            break
    # How soon each comes is a measurement: make bench-compact-music.
    assert heard and live and len(seen) == 32, (heard, live, seen)
    send(m, motion(349, 126), DOWN, UP)
    settle(m)
    assert button() == play
    assert all(pixels(m, 320 + j * 26, 224, 1, 1) != bytes([11]) for j in range(16))
    assert not m.tool("sound_measure", clocks=CLOCK // 4)["nonsilent_frames"]
    return heard, live, seen


def run(check, *args):
    with slot(), guest(Path("build")) as machine:
        return check(machine, *args)


def main():
    """MUSIC starts at STARTS times spread over more than two of its steps and most of TERM's half second:
    what else the desktop has to do at a change of bar depends on it."""
    with ThreadPoolExecutor(WORKERS) as pool:
        jobs = [pool.submit(run, handoffs)] + [pool.submit(run, music, i * START) for i in range(STARTS)]
        for job in jobs:
            job.result()
    print(f"Compact Music started, showed 32/32 steps in order and stopped, at {STARTS} start times")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
