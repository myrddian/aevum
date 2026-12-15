# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Check the published ROBOMAZE raster, including removal of software overlays."""

import sys

from compact_games import pixels
from lisp_demos import Machine
from railball import ESCAPE, tap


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
    vm.key("1")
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
    vm.key("q")
    vm.await_prompt("/>")
    assert "exit 0" in vm.console()[-3:]


if __name__ == "__main__":
    with Machine(*sys.argv[1:], "--disk-volatile") as machine:
        play(machine)
    print("Compact ROBOMAZE title, menu, maze, manual, editor and exit passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
