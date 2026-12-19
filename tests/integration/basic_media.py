# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Run Creative BASIC against the guest video, controller FIFO and audio devices."""

import sys

from workspace import Client


def step(c, clocks):
    c.tool("run_until", clocks=clocks)


def push(c, *events):
    for word in events:
        c.tool("input_push", word=word)


def pixel(c, x, y):
    return c.tool("frame_read", x=x, y=y, w=1, h=1)["rows"][0]


def cockpit(c, left=300, top=330):
    rows = []
    for offset in range(0, 64, 8):
        rows.extend(c.tool("frame_read", x=left, y=top + offset, w=64, h=8)["rows"])
    for y, row in enumerate(rows):
        for x in range(64):
            if row[x * 6:x * 6 + 6] == "29adff":
                return left + x, top + y
    raise AssertionError(c.screen())


def flight(c):
    c.wait_for_prompt()
    c.type("/demo/flight.bas\n", 26_000_000)
    video = c.tool("video_inspect")
    assert video["display_copper"]["effective"]["enabled"], c.screen()
    assert not video["display_copper"]["bad_list"]
    assert pixel(c, 0, 0) == "080a26" and pixel(c, 0, 180) == "241c5c"
    sky = pixel(c, 0, 470)
    assert cockpit(c) == (318, 368)
    assert c.tool("sound_measure", clocks=800_000)["nonsilent_frames"] > 0
    assert not any(v["env"] for v in c.tool("sound_inspect")["voices"])

    # A complete tap between statements must fire once, alongside the MOD.
    push(c, 0x0101002C, 0x0100002C, 0x0101004F)
    for _ in range(10):
        step(c, 300_000)
        sound = c.tool("sound_inspect")
        if any(v["env"] for v in sound["voices"]):
            assert any(ch["control"] & 1 for ch in sound["channels"])
            break
    else:
        raise AssertionError("No synth effect over the module")
    step(c, 3_000_000)
    push(c, 0x0100004F)
    step(c, 3_000_000)
    x, y = cockpit(c, 314)
    assert x > 318 and y == 368
    assert pixel(c, 0, 470) != sky
    assert not any(v["env"] for v in c.tool("sound_inspect")["voices"])

    # Left on the D-pad plus negative Y on the stick. Unplug with both held.
    push(c, 0x0401000D, 0x05018000)
    step(c, 4_000_000)
    push(c, 0x06000000)
    step(c, 3_000_000)
    moved = cockpit(c, x - 48, 320)
    assert moved[0] < x and moved[1] < y, moved
    step(c, 4_000_000)
    assert cockpit(c, x - 48, 320) == moved
    push(c, 0x01010028, 0x01000028)
    step(c, 6_000_000)
    assert f"Landed at {moved[0] - 14},{moved[1] - 8}" in c.wait_for_prompt()
    assert c.tool("sound_measure", clocks=1_000_000)["nonsilent_frames"] == 0


def listing(c, source):
    c.type("new\n" + source + "\n", 1_200_000)
    c.type("run\n", 7_000_000)


def drawing(c):
    c.type("basic\n", 24_000_000)
    listing(c, '''10 screen 640,480:rainbow
20 sprite 1,"/demo/ship.px":position 1,10,20:flip
30 move 1,6,-4:stop
40 ink 7:line 1,1,5,5:box 9,1,3,2:plot 13,2:flip
50 repeat:until tap(space)
60 copper off:ink 12:fill screen:flip
70 repeat:until tap(space)
80 sprite 1,off:paper 1:flip
90 repeat:until tap(space)''')
    assert "Stopped in 30" in c.wait_for_prompt("BASIC>")
    c.type("print spritex(1),spritey(1)\n", 1_000_000)
    assert "16 16" in c.wait_for_prompt("BASIC>")
    c.type("cont\n", 6_000_000)
    assert [pixel(c, 0, y) for y in (0, 80, 160)] == ["ff0000", "ffff00", "00ff00"]
    for x, y in ((3, 3), (11, 2), (13, 2), (23, 17)):
        assert pixel(c, x, y) == "fff1e8", (x, y, c.screen())
    push(c, 0x0101002C, 0x0100002C)
    step(c, 4_000_000)
    assert pixel(c, 3, 3) == "29adff" and pixel(c, 23, 17) == "fff1e8"
    push(c, 0x0101002C, 0x0100002C)
    step(c, 4_000_000)
    assert pixel(c, 23, 17) == "1d2b53"
    push(c, 0x0101002C, 0x0100002C)
    step(c, 3_000_000)
    c.wait_for_prompt("BASIC>")


def errors(c):
    for source, error in [
        ("copper begin:at line 100 ink 1,0:at line 99 ink 2,1", "Bad Copper scanline"),
        ("copper begin:for i=1 to 9:at line 0 ink i,0:next i", "Copper budget exceeded"),
        ("copper begin:at line 0 ink 1,rgb(0,0,256)", "Bad RGB component"),
        ('sprite 2,"/demo/flight.bas"', "Expected 16x16 PX file"),
        ("position 1,0,0", "No such sprite"),
        ("sound 128", "Bad note or duration"),
        ('music "/missing.mod"', "Cannot play MOD"),
    ]:
        listing(c, "10 screen 640,480\n20 " + source)
        lines = c.wait_for_prompt("BASIC>")
        assert lines[-2] == f"? {error} in 20", lines
        assert not c.tool("video_inspect")["display_copper"]["bad_list"]
    c.type("quit\n")
    c.wait_for_prompt()


def shell_lines(c, console):
    return [line for line in c.tool("console_cells", id=console)["lines"] if line]


def boot_shell(c):
    """DESKTOP's boot shell, once at its prompt: the console of the later of the two boot TERMs
    (TERM=ON), which takes the typing once it has started SHELL, or else the text pane's, 4."""
    for _ in range(40):
        terms = sorted(t["id"] for t in c.tool("task_list")["tasks"] if t["name"] == "TERM")
        owned = [x["id"] for x in c.tool("console_list")["consoles"] if terms and x["owner"] == terms[-1]]
        console = owned[0] if owned else 4 if not terms else None
        if console and len(terms) != 1 and shell_lines(c, console)[-1:] == ["/>"]:
            return console
        step(c, 25_000_000)
    raise AssertionError("no boot shell at its prompt")


def until(c, check, what):
    """Steps until check() holds: the typing reaches TERM's shell through the GUI, which this profile
    slows while it draws TERM's window in software."""
    for _ in range(40):
        if check():
            return
        step(c, 8_000_000)
    raise AssertionError(what)


def desktop(c):
    def send(text):
        c.tool("console_send", id=1, text=text + "\n")
        step(c, 32_000_000)

    for _ in range(3):
        step(c, 50_000_000)
    shell = boot_shell(c)
    send("basic")
    until(c, lambda: shell_lines(c, shell)[-1:] == ["BASIC>"], "BASIC's prompt")
    send('load "/demo/flight.bas"')
    send("run")
    until(c, lambda: pixel(c, 318, 368) == "29adff", "the flight's sprite")
    push(c, 0x01010029, 0x01000029)
    step(c, 32_000_000)
    until(c, lambda: c.tool("video_inspect")["width"] == 1024, "the desktop back on Break")
    until(c, lambda: any("Break in" in line for line in shell_lines(c, shell)), "Break in")
    send("cont")
    until(c, lambda: pixel(c, 318, 368) == "29adff", "the flight resumed")
    assert c.tool("sound_measure", clocks=500_000)["nonsilent_frames"] > 0
    push(c, 0x01010028, 0x01000028)
    step(c, 32_000_000)
    until(c, lambda: "Landed at 304,360" in shell_lines(c, shell), "the landing")
    until(c, lambda: c.tool("video_inspect")["width"] == 1024, "the desktop after the landing")
    send("quit")


if __name__ == "__main__":
    mcp, kernel, disk, gui = sys.argv[1:]
    with Client(mcp, "--disk", disk, "--disk-volatile", kernel) as machine:
        flight(machine)
        drawing(machine)
        errors(machine)
    # This desktop test specifically verifies display loans and resume.
    with Client(mcp, "--graphics", "emulator_2", "--disk", gui, "--disk-volatile", kernel) as machine:
        desktop(machine)
    print("basic: flight, graphics, sound, controller and desktop resume passed")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
