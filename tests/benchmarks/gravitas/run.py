# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Exercise GRAVITAS on the native guest, including compute/readback and the blitter."""

from lisp_demos import Machine


def published(machine):
    video = machine.tool("video_inspect")["v2"]
    if video["commit_refusals"] or video["upload_refusals"] or video["list_error"]:
        raise RuntimeError(video)
    return video["frame_published"]


def settle(machine, key):
    before = published(machine)
    machine.key(key)
    machine.await_state("new scene", lambda _: published(machine) >= before + 3, 5)


def region(machine, x, y):
    return machine.tool("frame_read", x=x, y=y, w=64, h=48)["rows"]


def interactive(machine):
    machine.await_state("two galaxies", lambda _: published(machine) >= 4, 10)
    machine.await_audio()
    sample = region(machine, 120, 280)
    machine.step(8000000)
    if sample == region(machine, 120, 280):
        raise RuntimeError("frozen collision")
    settle(machine, "b")
    counters = region(machine, 552, 88)
    machine.step(8000000)
    if counters[:18] == region(machine, 552, 88)[:18]:
        raise RuntimeError("telemetry tick counter is frozen")
    for col in (0, 1, 2, 3, 4, 5):
        digits = region(machine, 12 + col * 90, 90)[:16]
        if len(set("".join(digits))) < 4:
            raise RuntimeError("missing telemetry digits")
    settle(machine, "b")
    titles = set()
    for scene in "12345":
        settle(machine, scene)
        titles.add(tuple(region(machine, 530, 6)))
    if len(titles) != 5:
        raise RuntimeError("missing scene title")
    settle(machine, "4")
    settle(machine, " ")
    sample = region(machine, 288, 216)
    machine.step(10000000)
    if sample != region(machine, 288, 216):
        raise RuntimeError("pause failed")
    if machine.tool("sound_measure", clocks=1600000)["nonsilent_frames"]:
        raise RuntimeError("pause failed to silence voices")
    settle(machine, "r")
    machine.await_audio()
    settle(machine, "m")
    machine.step(15000000)
    if machine.tool("sound_measure", clocks=1600000)["nonsilent_frames"]:
        raise RuntimeError("mute failed")
    label = region(machine, 276, 10)
    settle(machine, "c")
    if label == region(machine, 276, 10):
        raise RuntimeError("CPU toggle failed")
    stats = region(machine, 20, 60)
    settle(machine, "b")
    if stats == region(machine, 20, 60):
        raise RuntimeError("telemetry toggle failed")
    settle(machine, "c")
    machine.key("q")
    machine.await_prompt("/>")
    if "exit 0" not in machine.console()[-3:]:
        raise RuntimeError(machine.console())


def benchmark(machine, mode):
    print("GRAVITAS", mode)
    machine.line("run gravitas " + mode)
    machine.await_prompt("/>")
    rows = machine.console()
    if mode == "wide" and "GRAVITAS native TEX enabled" not in rows:
        raise RuntimeError(rows)
    if "GRAVITAS 1920 force vectors and states matched" not in rows:
        raise RuntimeError(rows)
    if "GRAVITAS 640 resident states matched" not in rows or "exit 0" not in rows[-3:]:
        raise RuntimeError(rows)
    for row in rows[-14:-2]:
        print(row)


def guest(disk):
    return Machine("build/cons32-mcp", "build/kernel.c32n", "build/" + disk, "--disk-volatile")


if __name__ == "__main__":
    for mode in ("bench", "wide"):
        with guest("gravitas.img") as m:
            m.await_prompt("/>")
            benchmark(m, mode)
    with guest("shell.img") as m:
        m.await_prompt("/>")
        m.line("help demos")
        m.await_prompt("/>")
        if not any(row.startswith("run gravitas ") for row in m.console()):
            raise RuntimeError("GRAVITAS missing from help demos")
        m.line("run gravitas")
        interactive(m)
    with guest("gravitas-demo.img") as m:
        m.await_state("autoboot", lambda _: published(m) >= 3, 10)
        m.await_audio()
    print("GRAVITAS controls, animation, audio and compute passed")
