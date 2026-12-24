#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

set -eu

monitor=$1
mcp=$2
program=$3
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

# A 32 MiB image loads as the medium, and --disk-out exports the whole medium.
dd if=/dev/zero of="$scratch/source.img" bs=1048576 count=32 2>/dev/null
printf '\245' | dd of="$scratch/source.img" bs=1 seek=510 conv=notrunc 2>/dev/null
"$monitor" --native "$program" --disk "$scratch/source.img" --disk-out "$scratch/disk.img" \
    --frame "$scratch/frame.ppm" --wav "$scratch/audio.wav" > "$scratch/final"
total=$(sed -n 's/.* after \([0-9]*\) clocks.*/\1/p' "$scratch/final" | head -n 1)
test -n "$total"
grep -F 'TOS=00000001' "$scratch/final" >/dev/null

hex_bytes() {
    od -An -tx1 -j "$2" -N "$3" "$1" | tr -d '[:space:]'
}
test "$(wc -c < "$scratch/frame.ppm" | tr -d '[:space:]')" = 921615
test "$(hex_bytes "$scratch/frame.ppm" 0 15)" = 50360a363430203438300a3235350a
test "$(hex_bytes "$scratch/frame.ppm" 15 12)" = 00ff0000ff0000ff0000ff00
test "$(hex_bytes "$scratch/frame.ppm" 921603 12)" = 00ff0000ff0000ff0000ff00
test "$(hex_bytes "$scratch/audio.wav" 0 4)" = 52494646
test "$(hex_bytes "$scratch/audio.wav" 22 6)" = 020044ac0000
# Phase is below 0x800000 for the first five frames. After attack and voice volume the source
# is -32 times the frame number. Centre pan and master volume yield -16 times the frame number
# on both sides. On frame six the high pulse yields 191 before pan, then 93 left and 94 right.
# A synth write reaches the output two ticks later (docs/hardware/sound.md), so two silent frames
# come first.
test "$(hex_bytes "$scratch/audio.wav" 44 8)" = 0000000000000000
test "$(hex_bytes "$scratch/audio.wav" 52 24)" = f0fff0ffe0ffe0ffd0ffd0ffc0ffc0ffb0ffb0ff5d005e00
test "$(wc -c < "$scratch/disk.img" | tr -d '[:space:]')" = 33554432
test "$(hex_bytes "$scratch/disk.img" 510 1)" = a5
test "$(hex_bytes "$scratch/disk.img" 1024 4)" = 44332211
test "$(hex_bytes "$scratch/source.img" 510 1)" = a5
test "$(wc -c < "$scratch/source.img" | tr -d '[:space:]')" = 33554432

# Any size but 32 MiB is refused, naming both sizes: an 8 MiB image of peripherals v6 too.
for mib in 8 10; do
    dd if=/dev/zero of="$scratch/odd.img" bs=1048576 count=$mib 2>/dev/null
    if "$monitor" --native "$program" --disk "$scratch/odd.img" > "$scratch/odd.log" 2>&1; then
        echo "A $mib MiB disk image was accepted" >&2
        exit 1
    fi
    grep -F "is $((mib * 1048576)) bytes, but it must be 33554432 bytes (32 MiB)" "$scratch/odd.log" >/dev/null
done

# MCP loads a whole 32 MiB medium: the monitor's export with a mark in its last byte.
cp "$scratch/disk.img" "$scratch/full.img"
printf '\132' | dd of="$scratch/full.img" bs=1 seek=33554431 conv=notrunc 2>/dev/null
"$mcp" "$program" --disk "$scratch/full.img" --disk-out "$scratch/mcp.img" \
    <<'REQUESTS' > "$scratch/mcp.json"
{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"device-test","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}
{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"input_push","arguments":{"word":16842756}}}
{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"run_clocks","arguments":{"clocks":4000}}}
{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"memory_read","arguments":{"address":16384,"count":1}}}
REQUESTS
jq -e -s '
    length == 4 and
    .[1].result.structuredContent.accepted and
    ([.[2].result.structuredContent.state.phase, .[2].result.structuredContent.state.clocks]
     == ["Halted", '"$total"']) and
    .[3].result.structuredContent.values == [16842756]
' "$scratch/mcp.json" >/dev/null

# The same guest sector write survives a clean MCP EOF, and so does the last sector.
cmp "$scratch/full.img" "$scratch/mcp.img"
test "$(hex_bytes "$scratch/mcp.img" 33554431 1)" = 5a

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
