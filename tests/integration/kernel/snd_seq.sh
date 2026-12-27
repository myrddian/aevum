#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Usage: snd_seq.sh MCP KERNEL CC LD DISK-TOOL SYSTEM-IMG LIBC LIBSND
set -eu

mcp=$1
kernel=$2
cc=$3
ld=$4
disk_tool=$5
system_img=$6
libc=$7
libsnd=$8
here=$(cd "$(dirname "$0")" && pwd)
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"libsnd-seq","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'
STEP_CLOCKS=50000000
. "$here/session.sh"

"$cc" -I kernel/include -o "$scratch/client.o" "$here/snd-seq/client.c"
"$ld" --libc "$libc" -o "$scratch/SNDSEQ" "$scratch/client.o" "$libsnd"
cp "$system_img" "$scratch/snd.img"
"$disk_tool" "$scratch/snd.img" put "$scratch/SNDSEQ" /BIN/SNDSEQ

start sndseq
cmd 'run sndseq'
finish "$scratch/snd.img"
expect_lines 1 '/> run sndseq' '/>' 'snd-seq passed' 'exit 83'
echo 'snd-seq: synth timetable, stealing and resident sample passed'

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
