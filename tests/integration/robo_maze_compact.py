# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check the published ROBOMAZE raster, including removal of software overlays."""

import sys

from compact_games import pixels
from lisp_demos import Machine
from railball import ESCAPE, tap


def first_floor(vm, center):
    """Time slot selection and check both bass gates against the audible tracker."""
    kicks, acid, sub, melody = [], [], [], []
    previous_pitch = None
    previous = [False] * 3
    board = None
    vm.key("1")
    for ms in range(10, 10501, 10):
        vm.step(160_000)
        if board is None and ms % 50 == 0 and min(center()) >= 64:
            board = ms
        sound = vm.tool("sound_inspect")
        # Lead notes can retrigger without an idle gap. The four pitches
        # in the opening phrase are distinct and have no pitch effects.
        lead = sound["channels"][5]
        pitch = lead["rate"] if lead["control"] & 1 else None
        if pitch and pitch != previous_pitch:
            melody.append(ms)
        previous_pitch = pitch
        lanes = [sound["channels"][0], *sound["voices"][6:8]]
        for i, hits in enumerate((kicks, acid, sub)):
            active = lanes[i]["control"] & 1
            if active and not previous[i]:
                hits.append(ms)
            previous[i] = active
    assert board and board < 5000, (board, vm.console())

    # Clockwork Courier plays two sparse bars before the main beat.
    # Find the four half-note intervals to exclude the title's last kick.
    start = next((i for i in range(len(kicks) - 4)
                  if all(abs(kicks[j + 1] - kicks[j] - 937.5) <= 30 for j in range(i, i + 4))), None)
    assert start is not None, kicks
    origin = kicks[start]
    assert abs(origin - board) < 1000, (origin, board)
    # Two bars of pickup and the first full bar, in sixteenth notes at 128 BPM.
    # Allow for scheduler dispatch, independent register writes and 10 ms sampling.
    step_ms = 15000 / 128
    bass = (2, 9, 18, 25, 33, 34, 37, 38, 41, 42, 45, 46, 47)
    for hits, steps in ((kicks, (0, 8, 16, 24, 32, 36, 40, 44)), (acid, bass), (sub, bass),
                        (melody, (34, 37, 42, 46))):
        actual = [t - origin for t in hits if origin <= t < origin + 47.5 * step_ms]
        assert len(actual) == len(steps), (actual, steps)
        errors = [abs(t - step * step_ms) for t, step in zip(actual, steps)]
        assert max(errors) <= 30, (actual, errors)
    print(f"Compact Robo Maze floor visible in {board} ms, kick, lead and both bass gates on score")


def play(vm):
    def frame():
        video = vm.tool("video_inspect")
        status = video["v2"]
        assert status["inline_cp"] and not status["scene_width"], status
        assert not status["list_error"] and not status["commit_refusals"] and not status["upload_refusals"], status
        return status["frame_published"] if video["width"] == 1024 else 0

    def corner():
        return pixels(vm, 40, 144, 64, 32)

    def center():
        return pixels(vm, 240, 432, 64, 32)

    vm.await_prompt("/>")
    vm.line("run robomaze")
    vm.await_state("title and menu", lambda _: frame() >= 6 and {32, 37} <= set(center()))
    assert {48, 56} <= set(corner())
    start = frame()
    vm.key("n")
    vm.await_state("new maze menu", lambda _: frame() > start and {48, 56} <= set(corner()))
    first_floor(vm, center)
    vm.await_state("compiled Lisp pilot and floor", lambda _: frame() >= 14 and min(corner()) >= 64)
    floor = corner(), center()
    assert min(floor[1]) >= 64 and len(set(floor[0])) > 1
    for key, name, colors in (("h", "manual", {36, 40}), ("e", "editor", {33, 36, 37})):
        vm.key(key)
        vm.await_state(name, lambda _: colors <= set(center() if key == "h" else corner()))
        overlay = frame()
        if key == "h":
            vm.key("h")
        else:
            tap(vm, ESCAPE)
        # The tile refresh can briefly be correct before a final text pass
        # clobbers it. Wait for the HUD and several subsequent idle flips.
        vm.await_state(f"board after {name}", lambda _: frame() >= overlay + 8)
        assert (corner(), center()) == floor, name
        assert {33, 35} <= set(pixels(vm, 720, 176, 64, 32)), name
    # The first apply loads the compiler. The pilot must still be editable
    # and play through the same sound owner after closing the editor.
    vm.key("e")
    vm.await_state("pilot editor", lambda _: {33, 36, 37} <= set(corner()))
    tap(vm, 59)  # F2
    vm.await_state("board after first compile", lambda _: min(center()) >= 64)
    vm.key(" ")
    vm.step(32_000_000)
    assert vm.tool("sound_measure", clocks=1_600_000)["nonsilent_frames"] > 100
    vm.key("q")
    vm.await_prompt("/>")
    assert "exit 0" in vm.console()[-3:]
    assert vm.tool("sound_measure", clocks=1_600_000)["nonsilent_frames"] == 0


if __name__ == "__main__":
    with Machine(*sys.argv[1:], "--disk-volatile") as machine:
        play(machine)
    print("Compact ROBOMAZE title, menu, maze, manual, editor and exit passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
