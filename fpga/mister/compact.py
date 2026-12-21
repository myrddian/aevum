# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Stage the compact V2 source set in a fresh board or simulation directory."""
from pathlib import Path
import shutil
import sys

from board_scaler import pipeline_scaler

fpga = Path(__file__).resolve().parents[1]
shared = {
    "processor": "context word_valid",
    "memory": "ram_bus",
    "io": ("adapter adapter_decode adapter_reply disk disk_host disk_slots gamepads input_fifo io_ram keyboard "
           "mouse native_loader sector_buffer "
           "single_dma stream_fifo text_rows timer"),
    "sound": "",
    "mister": "download",
}


def stage(build):
    if (build / "CONS32.qsf").is_file():
        pipeline_scaler(build / "sys/ascal.vhd")
    font = (fpga.parent / "build/font8x16.bin").read_bytes()
    if len(font) != 4096:
        raise ValueError("Expected 256 characters with 16 rows each")
    for group, names in shared.items():
        target = build / "core" / group
        target.mkdir(parents=True)
        for name in names.split():
            shutil.copyfile(fpga / group / ("cons32_" + name + ".sv"), target / ("cons32_" + name + ".sv"))
        for unit in (fpga / group / "compact").glob("*.sv"):
            shutil.copyfile(unit, target / unit.name)
    for unit in (fpga / "processor/split").glob("*.sv"):
        shutil.copyfile(unit, build / "core/processor" / unit.name)
    for unit in (fpga / "sound/synth").glob("*.sv*"):
        shutil.copyfile(unit, build / "core/sound" / unit.name)
    shutil.copytree(fpga / "graphic/compact", build / "gfx")
    shutil.copyfile(fpga / "mister/cons32.sdc", build / "core/mister/cons32.sdc")
    shutil.copyfile(fpga / "mister/files.qip", build / "files.qip")
    (build / "boot_font.hex").write_bytes("".join(f"{b:02x}\n" for b in font).encode())


if __name__ == "__main__":
    stage(Path(sys.argv[1]).resolve())
