#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Usage: libgfx.sh MCP KERNEL SUPERVISOR DISK-TOOL SYSTEM-IMG LIBRARY PROBE UPLOAD
# LIBGFX's public calls: the library on the disk, then PROBE (libgfx/probe.c) on both kernels and
# UPLOAD (libgfx-v2/upload.c), whose pictures the host checks. The probe's sessions turn
# interrupts off and write a device register, so only the supervisor kernel runs them.
set -eu

mcp=$1
kernel=$2
supervisor=$3
disk_tool=$4
system_img=$5
library=$6
probe=$7
upload=$8

scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM
here=$(dirname "$0")

"$disk_tool" "$system_img" get /SYS/LIB/LIBGFX.O "$scratch/installed.o"
cmp "$library" "$scratch/installed.o"
cp "$system_img" "$scratch/gfx.img"
"$disk_tool" "$scratch/gfx.img" put "$probe" /BIN/TST/GFXPROBE
"$disk_tool" "$scratch/gfx.img" put "$upload" /BIN/TST/GFXUP
python3 -B "$here/libgfx_pixels.py" "$mcp" "$supervisor" "$scratch/gfx.img"
python3 -B "$here/libgfx_pixels.py" "$mcp" "$kernel" "$scratch/gfx.img" fills lines blits text
python3 -B "$here/libgfx_upload.py" "$mcp" "$supervisor" "$scratch/gfx.img"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
