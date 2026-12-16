# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Run the LIBKIT probe (an in-memory canvas, no desktop) on the shell image and read its verdicts."""

from pathlib import Path
import shutil
import subprocess
import tempfile

from workspace import Client

EXPECTED = ["create_unknown", "register_create", "fill_clips", "bevel_edges", "text_clips", "icon_draws",
            "decode_words"]


def main():
    with tempfile.TemporaryDirectory() as directory:
        image = Path(directory) / "kit.img"
        shutil.copyfile("build/shell.img", image)
        subprocess.run(["build/cons32-disk", str(image), "mkdir", "/TST"], check=True)
        subprocess.run(["build/cons32-disk", str(image), "put", "build/kit-probe", "/TST/KITPROBE"], check=True)
        with Client("build/cons32-mcp", "build/kernel.c32n", "--disk", str(image)) as client:
            client.wait_for_prompt()
            result = client.tool("guest.run", path="/TST/KITPROBE", timeoutMs=20000)
    lines = result["output"].splitlines()
    failed = [line for line in lines if line.startswith("FAIL")]
    missing = [name for name in EXPECTED if f"PASS {name}" not in lines]
    if result["exitCode"] != 0 or failed or missing:
        raise RuntimeError((result, failed, missing))
    print(f"LIBKIT {len(EXPECTED)} probes passed")


main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
