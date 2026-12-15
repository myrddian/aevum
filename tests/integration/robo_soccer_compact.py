# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Exercise the compact LIBGFX and LIBG2 soccer renderers through the guest shell."""

from pathlib import Path
import runpy
import sys

from lisp_demos import Machine


ART = runpy.run_path(str(Path(__file__).parents[2] / "examples/lisp/robo-soccer/pitch-art.py"))
WIDTH, HEIGHT = ART["WIDTH"], ART["HEIGHT"]
FIELD = bytes(ART["pitch"](x, y) for y in range(HEIGHT) for x in range(WIDTH))


def raster(machine, x, y, width, height):
    pixels = bytearray(width * height)
    for top in range(0, height, 64):
        for left in range(0, width, 64):
            w, h = min(64, width - left), min(64, height - top)
            rows = machine.tool("frame_read", layer="raster", x=x + left, y=y + top, w=w, h=h)["rows"]
            for row, data in enumerate(rows, top):
                offset = row * width + left
                pixels[offset:offset + w] = bytes.fromhex(data)
    return pixels


def match_frame(machine, previous=None):
    for _ in range(18):
        machine.step(3_200_000)
        pixels = raster(machine, 56, 111, WIDTH, HEIGHT)
        # Each team has a distinct body and highlight index.
        if not {8, 9, 10, 11}.issubset(pixels) or pixels == previous:
            continue
        for i, (actual, expected) in enumerate(zip(pixels, FIELD)):
            if actual != expected:
                assert actual in (7, 8, 9, 10, 11, 13), (i % WIDTH, i // WIDTH, actual, expected)
        assert pixels.count(13) > 20  # Ball and direction indicators.
        return pixels
    raise AssertionError(f"Expected both players moving on the pitch. Console {machine.console()}")


def play(machine, program):
    machine.await_prompt("/>")
    machine.line("run " + program)
    machine.await_state("looping score", lambda _: machine.tool("sound_inspect")["channels"][0]["control"] & 1)
    before = machine.tool("sound_inspect")["channels"][0]
    assert before["control"] & 64 and before["end"] > before["start"] and before["rate"] == 16384
    frame = match_frame(machine)
    match_frame(machine, frame)
    title = raster(machine, 48, 18, 64, 16)
    assert 0 < title.count(36) < 512  # The title contains visible text, with space around each letter.
    machine.await_audio()
    after = machine.tool("sound_inspect")["channels"][0]
    assert after["position"] != before["position"]
    status = machine.tool("video_inspect")["v2"]
    assert status["inline_cp"] and not status["scene_width"] and not status["list_error"], status
    assert not status["commit_refusals"] and not status["upload_refusals"], status
    machine.key("m")
    machine.await_state("music mute", lambda _: not machine.tool("sound_inspect")["channels"][0]["control"] & 1)
    machine.key("m")
    machine.await_state("music restart", lambda _: machine.tool("sound_inspect")["channels"][0]["control"] & 1)
    machine.key("q")
    machine.await_prompt("/>" if program == "duel" else "LISP>")
    assert not machine.tool("sound_inspect")["channels"][0]["control"] & 1


if __name__ == "__main__":
    mcp, kernel, image = sys.argv[1:]
    for demo in ("duel", "robolisp"):
        with Machine(mcp, kernel, image, "--disk-volatile") as system:
            play(system, demo)
        print(f"{demo} compact pitch, motion, text, music and exit passed", flush=True)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
