# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""DESKTOP's boot shell console on a desktop image (system/gui/term_open.HC): with TERM=ON, the
console of the later of the two boot TERMs (MAIN's, started first, owns the other); with TERM=OFF,
the text pane's, 4."""


def desk_console(tool):
    """The console now, or None while TERM has not made it yet."""
    terms = sorted(t["id"] for t in tool("task_list")["tasks"] if t["name"] == "TERM")
    if not terms:
        return 4
    owned = [c["id"] for c in tool("console_list")["consoles"] if len(terms) >= 2 and c["owner"] == terms[1]]
    return owned[0] if owned else None


def boot_shell(tool, step, tries=40):
    """Waits, calling step between tries, for DESKTOP's boot shell at its prompt; returns its console."""
    for _ in range(tries):
        console = desk_console(tool)
        if console:
            lines = [line for line in tool("console_cells", id=console)["lines"] if line]
            if lines[-1:] == ["/>"]:
                return console
        step()
    raise AssertionError("no boot shell at its prompt")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
