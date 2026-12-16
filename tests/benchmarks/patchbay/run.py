# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Native compiler, live editor, waveform generation and stereo playback."""
from lisp_demos import Machine


def launch(disk):
    return Machine("build/cons32-mcp", "build/kernel.c32n", "build/" + disk, "--disk-volatile")


def area(m, x, y, w=48, h=16):
    return m.tool("frame_read", x=x, y=y, w=w, h=h)["rows"]


def status(m, rgb):
    assert rgb in "".join(area(m, 24, 400)), (rgb, m.console()[-4:])
    video = m.tool("video_inspect")["v2"]
    assert not (video["list_error"] or video["upload_refusals"] or video["commit_refusals"])


def music(m):
    sound = m.tool("sound_measure", clocks=4800000)
    assert min(sound["rms_left"], sound["rms_right"]) > 80, sound
    assert max(sound["peak_left"], sound["peak_right"]) < 31000, sound


def ready(m):
    for _ in range(12):
        m.step(6000000)
        if "6be3c6" in "".join(area(m, 24, 400)):
            break
    status(m, "6be3c6")
    music(m)


def key(m, text):
    m.key(text)
    m.step(3500000)


def click(m, x, y):
    for word in [0x02000000 | (y << 10) | x, 0x03010001, 0x03000001]:
        m.tool("input_push", word=word)
    m.step(3500000)


def exercise(m):
    m.await_prompt("/>")
    m.line("help demos")
    m.await_prompt("/>")
    assert any(row.startswith("run patchbay ") for row in m.console()), m.console()
    m.line("run patchbay mouse")
    ready(m)
    m.step(12000000)
    channels = m.tool("sound_inspect")["channels"]
    assert any(c["end"] == 16383 and c["rate"] for c in channels), channels[0]
    initial = area(m, 502, 12, 34)
    # An invalid self-reference must leave the active DSP and transport running.
    key(m, "[bp")
    status(m, "fe7976")
    assert initial == area(m, 502, 12, 34)
    music(m)
    # Disconnect the original phase modulator and recompile a shorter voice.
    key(m, "r]bp")
    ready(m)
    assert initial != area(m, 502, 12, 34)
    before = area(m, 392, 128, 64, 64)
    click(m, 411, 191)
    status(m, "ffb364")
    assert before != area(m, 392, 128, 64, 64)
    click(m, 45, 405)
    ready(m)
    before = area(m, 532, 258)
    key(m, "c]]]]")
    assert before != area(m, 532, 258)
    key(m, "v ")
    m.step(48000000)
    quiet = m.tool("sound_measure", clocks=1600000)
    assert quiet["rms_left"] < 25, quiet
    key(m, "adgj")
    music(m)
    key(m, "q")
    m.await_prompt("/>")
    assert "exit 0" in m.console()[-3:], m.console()
    assert m.tool("sound_measure", clocks=1600000)["nonsilent_frames"] == 0


def scenes(m):
    ready(m)
    budgets = set()
    for i in range(4):
        if i:
            key(m, str(i+1))
            ready(m)
        assert area(m, 22+154*i, 69, 1, 1) == ["6be3c6"]
        budgets.add(tuple(area(m, 502, 12, 34)))
        music(m)
    assert len(budgets) == 4


if __name__ == "__main__":
    with launch("shell.img") as machine:
        exercise(machine)
    with launch("patchbay-demo.img") as machine:
        scenes(machine)
    print("PATCHBAY passed both boots, PP/GUS, loop rejection, routing, drawing, four patches and exit")
