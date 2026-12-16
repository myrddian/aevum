# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Run the separately loaded message port client and server through the kernel shims."""

from pathlib import Path
import shutil
import subprocess
import tempfile

from lisp_demos import Machine


with tempfile.TemporaryDirectory() as directory:
    image = str(Path(directory) / "ipc.img")
    shutil.copyfile("build/shell.img", image)
    subprocess.run(["build/cons32-disk", image, "put", "build/ipc-bench", "/WORK/IPC"], check=True)
    for graphics in ("emulator_1", "v2"):
        options = ("--disk-volatile", "--graphics", graphics)
        with Machine("build/cons32-mcp", "build/kernel.c32n", image, *options) as machine:
            machine.await_prompt("/>")
            machine.line("run /WORK/IPC")
            machine.await_line("exit 0", 10)
            results = [row for row in machine.console() if row.startswith("IPC ")]
            expected = ("0", "48", "shared 4096", "copy 4096", "shared 65536", "copy 65536")
            if [row[4:].split(" bytes ")[0] for row in results] != list(expected):
                raise RuntimeError(machine.console())
            print(graphics, *results, sep="\n")

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
