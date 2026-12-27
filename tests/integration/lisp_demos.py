# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Boot the standard image and exercise its compiled Lisp demo launchers and GFXDESK."""

import json
from pathlib import Path
import subprocess
import sys


class Machine:
    def __init__(self, mcp, kernel, image, *options):
        self.server = subprocess.Popen(
            [mcp, kernel, "--disk", image, *options],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True
        )
        self.serial = 0

    def __enter__(self):
        self.request("initialize", {
            "protocolVersion": "2025-11-25",
            "capabilities": {},
            "clientInfo": {"name": "lisp-demo-test", "version": "1"},
        })
        self.request("notifications/initialized", {}, notify=True)
        return self

    def __exit__(self, *exc):
        self.server.stdin.close()
        code = self.server.wait()
        self.server.stdout.close()
        if code != 0 and exc[0] is None:
            raise RuntimeError(f"MCP exited with {code}")

    def request(self, method, params, notify=False):
        message = {"jsonrpc": "2.0", "method": method, "params": params}
        if not notify:
            self.serial += 1
            message["id"] = self.serial
        print(json.dumps(message), file=self.server.stdin, flush=True)
        if notify:
            return None
        response = json.loads(self.server.stdout.readline())
        if response.get("id") != self.serial or "error" in response:
            raise RuntimeError(response)
        return response["result"]

    def tool(self, name, **arguments):
        result = self.request("tools/call", {"name": name, "arguments": arguments})
        if result.get("isError"):
            raise RuntimeError(result)
        return result["structuredContent"]

    def key(self, text):
        self.tool("console_type", text=text)

    def line(self, text):
        for start in range(0, len(text), 24):
            self.key(text[start:start + 24])
            self.step(1_000_000)
        self.key("\n")

    def step(self, clocks):
        result = self.tool("run_until", clocks=clocks)
        if result["stop"] != "Budget":
            raise RuntimeError(result)

    def console(self):
        rows = [line for line in self.tool("console_read")["lines"] if line]
        if any(row.startswith(("Error:", "DEBUG>", "TRAP task")) for row in rows):
            raise RuntimeError("\n".join(rows))
        return rows

    def await_state(self, description, predicate, steps=50):
        for _ in range(steps):
            self.step(10_000_000)
            if predicate(self.console()):
                return
        raise RuntimeError(f"Expected {description}\n" + "\n".join(self.console()))

    def await_line(self, line, steps=50):
        self.await_state(line, lambda rows: line in rows, steps)

    def await_prompt(self, prompt):
        self.await_state(prompt, lambda rows: rows[-1:] == [prompt])

    def pixel(self, x, y):
        return self.tool("frame_read", x=x, y=y, w=1, h=1)["rows"][0]

    def await_pixel(self, x, y, color, steps=50):
        self.await_state(f"{color} at {x},{y}", lambda _: self.pixel(x, y) == color, steps)

    def await_audio(self):
        for _ in range(10):
            audio = self.tool("sound_measure", clocks=1_600_000)
            self.console()
            if audio["nonsilent_frames"] > 0:
                return
        raise RuntimeError("Expected audible output from the native demo")


def test_robo(machine):
    machine.line("run robolisp")
    machine.await_line("Robo-Soccer: native trainer ready.")
    machine.await_state("Robo-Soccer match", lambda _: machine.tool("video_inspect")["v2"]["frame_published"] > 60)
    machine.await_audio()


def test_maze(machine, choice):
    machine.line("run maze")
    machine.await_line("Native Lisp demos")
    machine.key(choice)
    if choice == "1":
        machine.await_line("MZ board ready", 90)
    elif choice == "2":
        machine.await_state("3D raster flip", lambda _: machine.tool("video_inspect")["v2"]["frame_published"] > 0, 110)
    else:
        machine.await_prompt("LISP>")
        machine.line("(av-stop)")
        machine.await_line("(:GRAPHICS-CLOSED :SOUND-CLOSED)")
    if choice == "2":
        machine.key("q")
        machine.await_prompt("LISP>")


def test_star(machine):
    """Star Seeker walks its whole route: it leaves crumbs, finds the star and returns to Lisp."""
    machine.line("run maze")
    machine.await_line("Native Lisp demos")
    machine.key("3")
    machine.await_state("the maze", lambda _: machine.tool("video_inspect")["width"] == 640 and
                        machine.pixel(52, 72) != "090f1e" and machine.pixel(20, 20) == "090f1e", 110)
    rows = machine.tool("frame_read", layer="raster", x=48, y=17, w=8, h=16)["rows"]
    start = ord("S") * 16
    font = Path("build/font8x16.bin").read_bytes()[start:start + 16]
    assert [bytes.fromhex(row) for row in rows] == [
        bytes(21 if bits & (128 >> bit) else 16 for bit in range(8)) for bits in font], rows
    ready, playing = (380, 35), (450, 35)
    crumb, robot = (96, 116), (96, 122)  # both on the first tile
    assert machine.pixel(*ready) == "56e8c6" and machine.pixel(*playing) == "345166"
    assert machine.pixel(*robot) == "80eed0", machine.pixel(*robot)
    machine.key(" ")
    machine.await_audio()
    machine.await_pixel(*crumb, "a0dbc9")
    assert machine.pixel(*playing) == "56e8c6"
    machine.await_pixel(*ready, "56e8c6", 80)
    assert machine.pixel(544, 378) == "80eed0", "the robot did not reach the star"
    assert any("56e8c6" in row for row in machine.tool("frame_read", x=440, y=442, w=64, h=16)["rows"])
    machine.key("r")
    machine.await_pixel(*playing, "56e8c6")
    machine.key("q")
    machine.await_prompt("LISP>")


def test_gfxdesk(machine):
    """GFXDESK keeps a turning emblem and moving hills behind the window in front of them."""
    machine.line("run gfxdesk")
    machine.await_state("the desktop", lambda _: machine.tool("video_inspect")["width"] == 1024 and
                        machine.pixel(10, 10) == "484855")

    def picture():
        return [machine.tool("frame_read", x=x, y=y, w=64, h=64)["rows"] for x, y in ((392, 200), (120, 460))]

    # The frame, the top of the sky, the emblem's hub and the window in front, over the picture and beside it.
    still = {(100, 100): "6d6d55", (110, 116): "3060c0", (424, 352): "f0d040", (620, 420): "9191aa",
             (900, 600): "9191aa"}
    before = picture()
    for _ in range(8):
        machine.step(4_000_000)
        for (x, y), color in still.items():
            assert machine.pixel(x, y) == color, (x, y, machine.pixel(x, y))
    after = picture()
    assert before[0] != after[0], "the emblem does not turn"
    assert before[1] != after[1], "the hills do not move"
    machine.key("q")
    machine.await_state("exit 0", lambda rows: rows[-2:] == ["exit 0", "/>"])


def main():
    mcp, kernel, image, *modes = sys.argv[1:]
    special = {"robo": test_robo, "3": test_star, "gfxdesk": test_gfxdesk}
    for mode in modes or ["robo", "1", "2", "3", "4", "gfxdesk"]:
        with Machine(mcp, kernel, image, "--graphics", "v2") as machine:
            machine.await_prompt("/>")
            if mode in special:
                special[mode](machine)
            else:
                test_maze(machine, mode)
        print(f"Demo {mode} passed", flush=True)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
