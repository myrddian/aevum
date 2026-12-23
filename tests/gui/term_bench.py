# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""TERM against a text pane on the V2 desktop: a key's echo, one scrolled line, a whole redraw and a
flood, in a full-height window of 80 x 42 cells, and an idle desktop's CPU; for TERM also a whole-screen
selection and Page Up with it shown. A measurement, not a test (archive/research/perf-log.md, "TERM").

Both runs boot the same image, TERM=ON and a TERM=OFF copy (make/gui.mk), so DESKTOP's boot console
window is a TERM or a text pane in the same place. The window is moved to the top left and sized to
80 x 42 cells. Latency is the cycles from pushing the input to the window's region last changing to
what it settles at, in 50K-cycle steps (about 3 ms). Work is from sampled profiles (period 200):
the cycles any task but idle ran in a window after the input, less the same window with no input,
split into GUI2, TERM, SHELL and the kernel. Echo after idle waits 1.2 s and more with no input,
past TERM's back-off (system/term/term.c nap); busy echo waits 0.2 s and more."""

import shutil
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integration" / "gui"))

from lisp_demos import Machine  # noqa: E402
from create_screen import CLOCK, Desk, key, motion  # noqa: E402

ON, OFF = "build/compat/default.img", "build/term-off/compat/default.img"
STEP, MS = 50_000, 16_000
COLS, ROWS = 80, 42
# DESKTOP's boot window at (144, 96) is dragged by its title to (160, 16), and by its size button,
# the fourth from the right, to a body of 80 x 42 cells: TERM's has the 4-pixel margin and the
# 16-pixel bar, a text pane's an 8-pixel frame column each side.
LEFT, TOP = 160, 16
WIDTH = {"TERM": 8 * COLS + 24, "pane": 8 * COLS + 16}
ORIGIN = {"TERM": (LEFT + 4, TOP + 20), "pane": (LEFT + 8, TOP + 16)}
TEXT_W, TEXT_H = 8 * COLS, 16 * ROWS
PARK = (1016, 600)
KEY_A, BACKSPACE, SHIFT, PAGE_UP, PAGE_DOWN = 4, 42, 225, 75, 78
FLOOD_LINES = 2000
RUNS = 16


def typed(code, char):
    return [key(code), 0x07000000 | char, key(code, False)]


class Bench(Desk):
    def __init__(self, machine, kind):
        super().__init__(machine)
        self.kind = kind
        self.ox, self.oy = ORIGIN[kind]

    def wait_ms(self, ms):
        advance(self.m, ms * MS)

    def console(self):
        return next(c for c in self.m.tool("console_list")["consoles"] if (c["w"], c["h"]) == (COLS, ROWS))

    def cursor_cell(self):
        c = self.console()
        return (self.ox + 8 * c["cursor_x"], self.oy + 16 * c["cursor_y"], 8, 16)

    def text(self):
        return (self.ox, self.oy, TEXT_W, TEXT_H)

    def send(self, text):
        self.m.tool("console_send", id=self.console()["id"], text=text)

    def place(self):
        self.drag((300, 104), (300 - 144 + LEFT, 104 - 96 + TOP))
        self.step(2)
        grip = LEFT + 560 - 84
        self.drag((grip, TOP + 8), (grip + WIDTH[self.kind] - 560, TOP + 8 + 704 - 352))
        self.act(motion(*PARK), ticks=3)
        self.console()  # the window has 80 x 42 cells

    def settle_time(self, region, events, ms):
        """Pushes events and steps ms in STEPs, reading region each step: the cycles until region last
        changed to the image it ends at."""
        self.push(*events)
        shots = []
        for _ in range(ms * MS // STEP):
            self.m.step(STEP)
            shots.append(hash(tuple(bytes(r) for r in self.region(*region))))
        n = len(shots)
        while n > 0 and shots[n - 1] == shots[-1]:
            n -= 1
        assert n < len(shots) - 4, "the region was still changing at the end"
        assert n > 0, "the region did not change"
        return (n + 1) * STEP


def advance(m, cycles):
    while cycles > 0:
        m.step(min(cycles, 48_000_000))
        cycles -= 48_000_000


def profile(m, ms, entries):
    """Steps ms with a sampled profile running: the cycles, by GUI2, TERM, SHELL, kernel and idle."""
    m.tool("profile_start", period=200)
    advance(m, ms * MS)
    page = m.tool("profile_stop", **{"from": 0})
    out = Counter()
    while True:
        for f in page["functions"]:
            name = f["symbol"]
            if name is None:
                out["idle"] += f["samples"] * 200
            elif f["address"] in entries:
                out[entries[f["address"]]] += f["samples"] * 200
            else:
                out["kernel"] += f["samples"] * 200
        if page.get("next") is None:
            return out
        page = m.tool("profile_read", **{"from": page["next"]})


def entries(m):
    return {t["entry"]: ("GUI2" if t["name"] == "GUI" else t["name"]) for t in m.tool("task_list")["tasks"]}


def work(b, cases, ms):
    """The mean cycles, by part, of ms after each of cases' inputs, less ms after none. cases yields
    (events, undo) pairs; undo runs outside the profiles."""
    e = entries(b.m)
    with_input, without = Counter(), Counter()
    count = 0
    for events, undo in cases:
        b.push(*events)
        with_input.update(profile(b.m, ms, e))
        b.push(*undo)
        b.wait_ms(3 * ms + 600)  # the undo settles before the empty window
        without.update(profile(b.m, ms, e))
        count += 1
    parts = {k: (with_input[k] - without[k]) / count for k in ("GUI2", "TERM", "SHELL", "kernel")}
    parts["total"] = sum(parts.values())
    return parts


def echo(b, idle_ms):
    """A letter typed at the prompt and rubbed out again, RUNS times, each after idle_ms and a little
    more with no input: the latency of the letter showing, its mean and worst."""
    times = []
    for k in range(RUNS):
        b.wait_ms(idle_ms + (k * 17) % 41)
        cell = b.cursor_cell()
        times.append(b.settle_time(cell, typed(KEY_A, ord("a")), 160))
        b.act(*typed(BACKSPACE, 8), ticks=0)
        b.wait_ms(100)
    return sum(times) / len(times), max(times)


def echo_work(b, idle_ms):
    def cases():
        for k in range(RUNS // 2):
            b.wait_ms(idle_ms + (k * 17) % 41)
            yield typed(KEY_A, ord("a")), typed(BACKSPACE, 8)
            b.wait_ms(idle_ms)
    return work(b, cases(), 150)


def scrolled(b):
    """Return at the bottom prompt, after ls has put varied rows on screen: one line scrolls."""
    b.send("ls /BIN\n")
    b.wait_ms(500)
    lat = sum(b.settle_time(b.text(), [0x0700000A], 200) for _ in range(4)) / 4
    return lat, work(b, (([0x0700000A], []) for _ in range(RUNS // 2)), 150)


def page_events(b, up):
    if b.kind == "pane":
        code = PAGE_UP if up else PAGE_DOWN
        return [key(SHIFT), key(code), key(code, False), key(SHIFT, False)]
    # TERM's scroll bar trough, above or below its thumb, pages through history.
    x = LEFT + WIDTH["TERM"] - 12
    y = TOP + 16 + (40 if up else 688 - 40)
    return [motion(x, y), 0x03010001, 0x03000001, motion(*PARK)]


def redraw_page(b):
    """Page Up through history, filled first by ls, and Page Down back: each a whole redraw."""
    for _ in range(12):
        b.send("ls /BIN\n")
        b.wait_ms(100)
    b.wait_ms(500)
    lat = b.settle_time(b.text(), page_events(b, True), 500)
    b.act(*page_events(b, False), ticks=1)
    return lat, work(b, ((page_events(b, True), page_events(b, False)) for _ in range(RUNS // 2)), 500)


def cell(col, row):
    x, y = ORIGIN["TERM"]
    return x + 8 * col + 4, y + 16 * row + 8


def selection(b):
    """TERM only: the whole screen selected by a drag, and Page Up with that selection shown."""
    select = [motion(*cell(0, 0)), 0x03010001, motion(*cell(COLS - 1, ROWS - 1)), 0x03000001, motion(*PARK)]
    clear = [motion(*cell(10, 5)), 0x03010001, 0x03000001, motion(*PARK)]
    drag = work(b, ((select, clear) for _ in range(RUNS // 2)), 500)
    b.act(*select, ticks=1)
    page = work(b, ((page_events(b, True), page_events(b, False)) for _ in range(RUNS // 2)), 500)
    b.act(*clear, ticks=1)
    return drag, page


def resize_events(b, rows):
    grip = LEFT + WIDTH[b.kind] - 84
    y = TOP + 8
    return [motion(grip, y), 0x03010001, motion(grip, y + 16 * rows), 0x03000001, motion(*PARK)]


def redraw_resize(b):
    """The window one row shorter and back: each a whole redraw, which ends about a
    second after the drag, well after the window has gone blank."""
    lat = b.settle_time(b.text(), resize_events(b, -1), 1200)
    b.act(*resize_events(b, 1), ticks=1)
    return lat, work(b, ((resize_events(b, -1), resize_events(b, 1)) for _ in range(RUNS // 2)), 1200)


def flood(b):
    """cat of FLOOD_LINES lines of ls /BIN's output: the cycles to the last line on screen, read on the
    window's bottom four rows every 1M cycles, and the work over the flood."""
    e = entries(b.m)
    rows = (b.ox, b.oy + TEXT_H - 64, TEXT_W, 64)
    b.send("cat /FLOOD.TXT\n")
    m, shots = b.m, []
    for _ in range(1200):
        m.step(1_000_000)
        shots.append(hash(tuple(bytes(r) for r in b.region(*rows))))
        if len(shots) > 64 and len(set(shots[-48:])) == 1:
            break
    n = len(shots)
    while n > 0 and shots[n - 1] == shots[-1]:
        n -= 1
    cycles = (n + 1) * 1_000_000
    return cycles, profile_window(b, e, cycles)


def profile_window(b, e, cycles):
    """The work of a flood of the same length again, from a profile of its first cycles."""
    b.send("cat /FLOOD.TXT\n")
    parts = profile(b.m, cycles // MS, e)
    b.wait_ms(4000)
    return {k: parts[k] for k in ("GUI2", "TERM", "SHELL", "kernel")}


def idle_cpu(m):
    """The share of 10 s with no input that tasks other than idle ran."""
    parts = profile(m, 10_000, entries(m))
    return 1 - parts["idle"] / sum(parts.values()), parts


def flood_file(tmp):
    """ls /BIN's output at 80 columns, 7 names a line down the columns as ls lays them out, directories
    first, repeated to FLOOD_LINES lines."""
    names = subprocess.run(["build/aevum-disk", ON, "ls", "/BIN"], check=True, capture_output=True, text=True)
    names = sorted((line.split("\t")[0] + ("/" if "<DIR>" in line else "") for line in names.stdout.splitlines()),
                   key=lambda name: (not name.endswith("/"), name))
    down = (len(names) + 6) // 7
    lines = ["".join(f"{names[c * down + r]:<9}" for c in range(7) if c * down + r < len(names)).rstrip()
             for r in range(down)]
    path = Path(tmp) / "flood.txt"
    path.write_text("\n".join((lines * FLOOD_LINES)[:FLOOD_LINES]) + "\n")
    return path


def run(image, kind, tmp, flood_path, only):
    disk = Path(tmp) / f"{kind}.img"
    shutil.copyfile(image, disk)
    subprocess.run(["build/aevum-disk", disk, "put", flood_path, "/FLOOD.TXT"], check=True)
    with Machine("build/aevum-mcp", "build/kernel.c32n", disk, "--graphics", "v2") as machine:
        b = Bench(machine, kind)
        b.step(8)
        if "idle" in only:
            share, parts = idle_cpu(machine)
            print(f"{kind} idle desktop: {100 * share:.1f}% busy, " +
                  fmt(parts, ("GUI2", "TERM", "TERMWAKE", "SHELL", "kernel")))
        b.place()
        b.step(2)
        if "echo" in only:
            for name, idle in (("busy", 200), ("after idle", 1200)):
                mean, worst = echo(b, idle)
                print(f"{kind} echo {name}: latency mean {mean:,.0f} worst {worst:,.0f}; work",
                      fmt(echo_work(b, idle)))
        if "redraw" in only:
            report(kind, "scrolled line, history filling", *scrolled(b))
            report(kind, "Page Up", *redraw_page(b))
            report(kind, "resize by a row", *redraw_resize(b))
            if kind == "TERM":
                drag, page = selection(b)
                print(f"{kind} whole screen selected by a drag: work", fmt(drag))
                print(f"{kind} Page Up with the whole screen selected: work", fmt(page))
        if "flood" in only:
            cycles, parts = flood(b)
            print(f"{kind} flood of {FLOOD_LINES} lines: {cycles:,} cycles to the last line; work", fmt(parts))
            report(kind, "scrolled line, history full", *scrolled(b))


def report(kind, name, latency, parts):
    print(f"{kind} {name}: latency {latency:,.0f}; work", fmt(parts))


def fmt(parts, keys=("GUI2", "TERM", "SHELL", "kernel", "total")):
    return ", ".join(f"{k} {parts.get(k, 0) / 1e6:.2f}M" for k in keys if k in parts)


def main():
    only = sys.argv[1:] or ["idle", "echo", "redraw", "flood"]
    with tempfile.TemporaryDirectory() as tmp:
        path = flood_file(tmp)
        run(OFF, "pane", tmp, path, only)
        run(ON, "TERM", tmp, path, only)


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
