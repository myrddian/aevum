# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.


"""Edit the score via the GUI and check the synthesiser while the roll is being painted."""

from pathlib import Path
import struct
import subprocess
import tempfile

from lisp_demos import Machine


def point(step, note):
    return 0x02000000 | ((180 + (71 - note) * 16) << 10) | (589 + step * 26)


def run(m):
    def send(text="", events=(), clocks=15_000_000):
        m.tool("console_send", id=1, events=list(events) + [0x07000000 | ord(c) for c in text])
        if clocks:
            m.step(clocks)

    def shell():
        return [line for line in m.tool("console_cells", id=3)["lines"] if line][-5:]

    def close_editor():
        send("q")
        for _ in range(6):
            if shell()[-1] == "/>":
                return
            m.step(5_000_000)
        assert shell()[-1] == "/>", shell()

    def note(step, pitch, colour):
        p = point(step, pitch)
        # Wait for the published editor raster before starting an audio measurement.
        for attempt in range(9):
            if attempt:
                m.step(10_000_000)
            pixel = m.tool("frame_read", layer="raster", x=p & 1023, y=(p >> 10) & 1023, w=1, h=1)
            if pixel["rows"] == [colour]:
                break
        assert pixel["rows"] == [colour], (step, pitch, pixel, shell())

    def voices():
        return m.tool("sound_inspect")["voices"]

    for _ in range(3):
        m.step(50_000_000)
    send("music\n", clocks=50_000_000)
    note(0, 64, "0a")
    send(" ", clocks=0)
    # E4 held for two sixteenths, G4, rest, A4 held, G4, E4.
    heard = []
    for _ in range(32):
        stats = m.tool("sound_measure", clocks=500_000)
        v = voices()[0]
        pitch = v["freq"] if v["control"] & 1 else 0
        if pitch and not heard:
            assert stats["peak_left"] and stats["peak_right"]
        if (heard or pitch) and (not heard or heard[-1] != pitch):
            heard.append(pitch)
    assert heard[:6] == [125402, 149129, 0, 167392, 149129, 125402], heard
    send(" ")
    assert m.tool("sound_measure", clocks=1_600_000)["nonsilent_frames"] == 0
    send("s")
    close_editor()

    send("music /WORK/LOOP.MUS\n", clocks=50_000_000)
    note(0, 64, "01")
    send(events=[point(0, 69), 0x03010001, point(3, 69), 0x03000001], clocks=0)
    stats = m.tool("sound_measure", clocks=8_000_000)
    assert stats["nonsilent_frames"] > 2000 and voices()[4]["freq"] == 167392, stats
    m.step(15_000_000)
    note(3, 69, "0a")
    send(events=[point(2, 69), 0x03010003, 0x03000003])
    note(0, 69, "01")
    send("z")
    note(3, 69, "0a")
    send("c")
    send("2v")
    note(3, 69, "0c")
    send("w+")
    send("m")
    send("s")
    close_editor()
    send("music /WORK/LOOP.MUS\n", clocks=50_000_000)
    note(3, 69, "0a")
    close_editor()
    send("music -play /WORK/LOOP.MUS\n", clocks=40_000_000)
    samples = []
    for _ in range(36):
        m.step(1_000_000)
        lead, muted = voices()[:2]
        assert not muted["control"] & 1
        samples.append(lead["freq"] if lead["control"] & 1 else 0)
    assert 167392 in samples and 0 in samples, (samples, shell())
    send("q", clocks=25_000_000)
    assert shell()[-1] == "/>", shell()
    assert m.tool("sound_measure", clocks=1_600_000)["nonsilent_frames"] == 0


def verify(image, folder):
    path = Path(folder) / "loop.mus"
    subprocess.run(["build/cons32-disk", image, "get", "/WORK/LOOP.MUS", str(path)], check=True)
    data = path.read_bytes()
    assert len(data) == 280
    assert struct.unpack("<4sIII", data[:16]) == (b"MUS1", 125, 1, 2)
    assert data[16:20] == bytes([2, 1, 1, 3])
    row = bytes([69, 1, 1, 1]) + bytes(60)
    assert data[24:] == row + row + bytes(128)


with tempfile.TemporaryDirectory() as folder:
    for device in ("v1", "v2"):
        image = str(Path(folder) / f"{device}.img")
        disk = "build/gui-v2.img" if device == "v2" else "build/gui-v1.img"
        with Machine("build/cons32-mcp", "build/kernel.c32n", disk,
                     "--graphics", "emulator_2" if device == "v2" else "emulator_1", "--disk-out", image) as machine:
            run(machine)
        verify(image, folder)
        print(f"MUSIC {device} piano roll, timing, clipboard, save, replay and silence passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
