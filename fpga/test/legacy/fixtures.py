# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Reproduce the full core fixtures with the last pre-private-register toolchain.

Run python3 -I fpga/test/legacy/fixtures.py rebuild /path/to/4abc226d from the current tree.
The full core implements C32U v3 and C32N v6. The production compiler and assembler
target the compact core and must never supply a private-register program to this CPU.
"""

import gzip
from hashlib import sha256
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
TESTS = HERE.parent
GUEST = TESTS / "io_guest.c"
HEADERS = {".c32u": b"C32U\x03\0\0\0", ".c32n": b"C32N\x06\0\0\0"}


def rebuild(root):
    subprocess.run(["make", "-C", root, "CC=clang", "build/cons32cc",
                    "build/cons32-microasm", "build/native-stack-v6.c32u"], check=True)
    build = root / "build"
    asm = build / "cons32-microasm"
    subprocess.run([build / "cons32cc", "--compile-all", "-nostart", GUEST,
                    "-o", build / "guest.c32n"], check=True)
    images = {
        "stack.c32u": (build / "native-stack-v6.c32u").read_bytes(),
        "guest.c32n": (build / "guest.c32n").read_bytes(),
        "tone.c32u": subprocess.check_output([asm, TESTS / "sound-demo.uasm"]),
        "memory.c32u": subprocess.check_output([asm, TESTS.parents[1] / "examples/memory.uasm"]),
    }
    for name, data in images.items():
        if not data.startswith(HEADERS[Path(name).suffix]):
            raise ValueError("Expected the 4abc226d toolchain for " + name)
        (HERE / (name + ".gz")).write_bytes(gzip.compress(data, mtime=0))
    (HERE / "guest.sha256").write_text(sha256(GUEST.read_bytes()).hexdigest() + "\n")


def fixture(name):
    data = gzip.decompress((HERE / (name + ".gz")).read_bytes())
    if not data.startswith(HEADERS[Path(name).suffix]):
        raise ValueError("Incompatible full-core image " + name)
    return data


def sound(work, memory):
    # Both demos use only common operations. Reject a changed payload instead
    # of forwarding a v4 header or silently substituting a different program.
    for name, current in (("tone", work / "tone-current.uco"), ("memory", memory)):
        data = fixture(name + ".c32u")
        actual = current.read_bytes()
        if actual[:8] not in (HEADERS[".c32u"], b"C32U\x04\0\0\0") or actual[8:] != data[8:]:
            raise ValueError("Unexpected " + name + " image. Regenerate the full-core fixtures.")
        (work / ("tone.uco" if name == "tone" else "memory.c32u")).write_bytes(data)


def main(mode, directory, *args):
    work = Path(directory).resolve()
    if mode == "rebuild":
        rebuild(work)
    elif mode == "io":
        if sha256(GUEST.read_bytes()).hexdigest() != (HERE / "guest.sha256").read_text().strip():
            raise ValueError("io_guest.c changed. Regenerate the full-core fixtures.")
        for name in ("guest.c32n", "stack.c32u"):
            (work / name).write_bytes(fixture(name))
    elif mode == "sound":
        sound(work, Path(args[0]))
    else:
        raise ValueError(mode)


if __name__ == "__main__":
    main(*sys.argv[1:])
