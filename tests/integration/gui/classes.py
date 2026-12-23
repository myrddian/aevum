# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""The compact V2 desktop has no class registry of its own: the requests that gui.v1 once had for one, 16
and 19 to 21, are refused as unknown ones are (../objserv.py has the registry)."""

import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gui"))

from compact_bench import IMAGE, guest, settle  # noqa: E402
from desk_shell import boot_shell  # noqa: E402
from menus import BUILD  # noqa: E402
from objserv import Probe, all_passed, image  # noqa: E402


def main():
    with tempfile.TemporaryDirectory() as tmp:
        with guest(BUILD, image(tmp, IMAGE, "classes.img", {})) as m:
            settle(m, 8)  # the kernel is up, and TERM has been asked for
            probe = Probe(m, boot_shell(m.tool, lambda: settle(m, 1)), lambda m: settle(m, 1))
            all_passed(probe, "gui", 4)
    print("classes: gui.v1 refuses the registry's old requests")


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
