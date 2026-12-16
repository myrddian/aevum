# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Run the actual guest, graphics and stereo DSP against both boot paths."""
from lisp_demos import Machine


def guest(disk):
    return Machine("build/cons32-mcp", "build/kernel.c32n", "build/" + disk, "--disk-volatile")


def published(machine):
    video = machine.tool("video_inspect")["v2"]
    if video["commit_refusals"] or video["upload_refusals"] or video["list_error"]:
        raise RuntimeError(video)
    return video["frame_published"]


def region(machine, x, y, w=64, h=24):
    return tuple(machine.tool("frame_read", x=x, y=y, w=w, h=h)["rows"])


def measure(machine, clocks=1600000):
    s = machine.tool("sound_measure", clocks=clocks)
    if s["frames"] != clocks*44100//16000000 or max(s["peak_left"], s["peak_right"]) >= 31000:
        raise RuntimeError(s)
    return max(s["rms_left"], s["rms_right"])


def press(machine, keys):
    before = published(machine)
    machine.key(keys)
    machine.step(1800000)
    if published(machine) < before + 2:
        raise RuntimeError("panel stalled on " + keys)


def score_position(machine):
    # The active column has a mint top edge. Sample all sixteen positions
    # so that a step outside the first two columns is visible too.
    active = [i for i in range(16) if region(machine, 88 + 33*i, 143, 1, 1) == ("64efcf",)]
    if len(active) != 1:
        raise RuntimeError(f"expected one score cursor, found {active}")
    return active[0]


def tour(machine):
    machine.await_state("panel", lambda _: published(machine) >= 4, 12)
    for n in range(6):
        if region(machine, 30+101*n, 70, 1, 1) != ("64efcf",):
            raise RuntimeError(f"missing tour patch {n+1}")
        for length in [76800000, 76800000]:
            if measure(machine, length) < 500:
                raise RuntimeError(f"quiet tour patch {n+1}")
    if region(machine, 30, 70, 1, 1) != ("64efcf",):
        raise RuntimeError("tour did not wrap")
    start = score_position(machine)
    # One 6615-sample step takes 2.4 million emulator clocks.
    machine.step(2800000)
    if (score_position(machine) - start) % 16 not in (1, 2):
        raise RuntimeError("stalled score")


def play(machine):
    machine.line("help demos")
    machine.await_prompt("/>")
    if not any(line.startswith("run overtone ") for line in machine.console()):
        raise RuntimeError("OVERTONE missing from help demos")
    machine.line("run overtone")
    machine.await_state("panel", lambda _: published(machine) >= 4, 12)
    if measure(machine) < 200:
        raise RuntimeError("no music")
    press(machine, " ")
    if measure(machine) < 30:
        raise RuntimeError("abrupt release")
    machine.step(48000000)
    if measure(machine) > 16:
        raise RuntimeError("did not decay")
    contour = region(machine, 116, 231)
    press(machine, "+++")
    if region(machine, 116, 231) == contour:
        raise RuntimeError("attack did not change")
    for i, key in enumerate("zxcv"):
        x = 20 + 152*i
        on = region(machine, x, 332)
        press(machine, key)
        if region(machine, x, 332) == on:
            raise RuntimeError("bypass failed " + key)
    press(machine, "3ak")
    if measure(machine) < 200:
        raise RuntimeError("silent keyboard")
    for x in (50, 575):
        if region(machine, x, 431, 1, 1) != ("223f46",):
            raise RuntimeError("key not lit")
    press(machine, "zxcv6")
    if measure(machine) < 200:
        raise RuntimeError("silent preset change")
    machine.key("q")
    machine.await_prompt("/>")
    if "exit 0" not in machine.console()[-3:] or measure(machine) != 0:
        raise RuntimeError("failed to restore audio")


if __name__ == "__main__":
    with guest("shell.img") as m:
        m.await_prompt("/>")
        play(m)
    with guest("overtone-demo.img") as m:
        tour(m)
    print("OVERTONE keyboard, effects, release, tour and both boot paths passed")
