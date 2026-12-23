# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Count visible changes on compact V2, independently of the GUI's FPS display."""

import argparse
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

from compact import DOWN, UP, Machine, motion
from desk_shell import desk_console

CLOCK = 16_000_000
HZ = 60
SECONDS = 5


# The desktop image: default.img, or the TERM=OFF copy a make rule names (ruling R14, make/gui.mk).
IMAGE = os.environ.get("GUI_DESKTOP_IMAGE", "build/default.img")


def guest(build, disk=None):
    return Machine(build / "aevum-mcp", build / "kernel.c32n", disk or Path(IMAGE),
                   "--disk-volatile", "--graphics", "v2")


def load_disk(build, tmp):
    disk = Path(tmp) / "console.img"
    shutil.copyfile(IMAGE, disk)
    subprocess.run([build / "aevum-disk", disk, "put", "build/gui-console-load",
                    "/BIN/TST/LOAD"], check=True)
    return disk


def send(m, *events):
    for event in events:
        m.tool("input_push", word=event)


def keys(text):
    return [0x07000000 | ord(c) for c in text]


def pixels(m, x, y, w, h):
    rows = m.tool("frame_read", layer="raster", x=x, y=y, w=w, h=h)["rows"]
    return bytes.fromhex("".join(rows))


def video(m):
    state = m.tool("video_inspect")
    v = state["v2"]
    assert state["width"] == 1024 and v["inline_cp"] and v["frame_published"], state
    assert not (v["list_error"] or v["commit_refusals"] or v["upload_refusals"]), v
    return state


def desk_shell(m):
    """DESKTOP's boot shell console (desk_shell.py), 4 with TERM=OFF."""
    return desk_console(m.tool) or 4


def settle(m, seconds=2):
    for _ in range(seconds):
        m.step(CLOCK)
    assert not any("error" in s or "TRAP" in s for s in m.console()), m.console()
    return video(m)


def shell_ready(m, console=4):
    """Waits for the prompt: a shell drops what is typed before it has started. Its console may still be
    to come."""
    for _ in range(20):
        made = any(c["id"] == console for c in m.tool("console_list")["consoles"])
        if made and [line for line in m.tool("console_cells", id=console)["lines"] if line][-1:] == ["/>"]:
            return
        settle(m, 1)
    raise AssertionError("the shell did not start")


def frames(m, count):
    # Start at a refresh boundary, rounding up so no sample misses a flip.
    start = video(m)["frame"]
    last = 0
    for i in range(1, count + 1):
        now = (i * CLOCK + HZ - 1) // HZ
        m.step(now - last)
        last = now
        assert video(m)["frame"] == start + i
        yield i


def sample(m, mode):
    if mode == "pointer":
        line = b"".join(pixels(m, x, 589, 64, 1) for x in range(704, 1024, 64))
        assert line.count(64) <= 1, "pointer trail"
        return line.find(bytes([64]))
    if mode == "drag":
        line = b"".join(pixels(m, x, 114, 64, 1) for x in range(128, 576, 64))
        return line.find(bytes([1]) * 6)
    return pixels(m, 152, 112, 64, 16)


def rate(m, mode):
    previous = sample(m, mode)
    changed = 0
    clock = frames(m, SECONDS * HZ)
    for i in range(SECONDS * HZ):
        if mode == "pointer":
            send(m, motion(745 + (i % 60) * 4, 590))
        if mode == "drag":
            send(m, motion(240 + (i % 40) * 8, 104))
        next(clock)
        here = sample(m, mode)
        changed += here != previous
        previous = here
    assert changed, mode
    print(f"{mode}  {changed}/{SECONDS * HZ}  {changed / SECONDS:.1f} changes/s", flush=True)
    settle(m)


def latency(m, name, events, visible):
    assert not visible(), name
    send(m, *events)
    first = None
    for i in frames(m, 120):
        if first is None and visible():
            first = i
    assert first and visible(), name
    print(f"{name}  {first} refreshes  {1000 * first / HZ:.0f} ms")


def interaction(build):
    with guest(build) as m:
        settle(m, 8)
        title = pixels(m, 152, 112, 48, 16)
        prompt = pixels(m, 176, 176, 8, 16)
        listing = pixels(m, 152, 144, 32, 16)
        latency(m, "ls and prompt", keys("ls\n"), lambda: pixels(m, 176, 176, 8, 16) != prompt
                and pixels(m, 152, 144, 32, 16) != listing)
        send(m, motion(842, 397))
        settle(m)
        send(m, motion(240, 104), DOWN)
        settle(m)

        def moved():
            return pixels(m, 240, 144, 48, 16) == title

        latency(m, "first move", [motion(328, 136)], moved)
        m.step(CLOCK // 2)
        send(m, UP)
        m.step(CLOCK // 2)
        settle(m)
        cursor = pixels(m, 264, 208, 8, 16)
        latency(m, "letter", keys("a"), lambda: pixels(m, 264, 208, 8, 16) != cursor)
        latency(m, "minimise", [motion(731, 135), DOWN, UP], lambda: not moved())
        # The shell's taskbar button, the first on the screen's last row.
        latency(m, "restore", [motion(139, 760), DOWN, UP], moved)


def crowd(build, windows):
    """The front one of windows overlapping shells, dragged by its title across the others."""
    with guest(build) as m:
        settle(m, 8)
        for _ in range(windows - 1):
            send(m, 0x01010043, 0x01000043, *keys("shell\n"))
            settle(m, 3)
        # Where the cascade puts the last (DeskOpen), 560 pixels wide.
        x = min(144 + 112 * ((windows - 1) % 4), 464)
        y = 96 + 48 * ((windows - 1) % 5)
        send(m, motion(x + 96, y + 8), DOWN)
        settle(m)
        previous = None
        changed = 0
        clock = frames(m, SECONDS * HZ)
        for i in range(SECONDS * HZ):
            send(m, motion(x + 96 - (i % 24) * 8, y + 8))
            next(clock)
            here = b"".join(pixels(m, left, y + 24, 64, 1) for left in range(128, 1024, 64))
            changed += previous is not None and here != previous
            previous = here
        assert changed
        print(f"drag over {windows - 1}  {changed}/{SECONDS * HZ}  {changed / SECONDS:.1f} changes/s", flush=True)
        send(m, UP)
        settle(m)


def run(build):
    with guest(build) as m:
        settle(m, 8)
        send(m, *keys("ls\n"))
        settle(m)
        rate(m, "pointer")
        send(m, motion(240, 104), DOWN)
        settle(m)
        rate(m, "drag")
        send(m, UP)
        settle(m)
    with tempfile.TemporaryDirectory() as tmp:
        for mode, cmd in (("numbers", "FLOOD 600 1"), ("dense", "LOAD")):
            with guest(build, load_disk(build, tmp) if mode == "dense" else None) as m:
                settle(m, 8)
                shell_ready(m)
                m.tool("console_send", id=4, text=f"/BIN/TST/{cmd}\n")
                settle(m)
                rate(m, mode)
                settle(m, 5)
                lines = m.tool("console_cells", id=4)["lines"]
                assert lines[-2].startswith("600") and lines[-1].startswith("/>"), lines
    interaction(build)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=Path, default=Path("build"))
    parser.add_argument("--windows", type=int, nargs="+", help="only drag the front one of this many shells")
    args = parser.parse_args()
    for count in args.windows or []:
        crowd(args.build, count)
    if not args.windows:
        run(args.build)

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
