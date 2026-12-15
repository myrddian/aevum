#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
mcp=build/cons32-mcp
kernel=build/kernel.c32n
disk=build/cons32-disk
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
system_img=$scratch/sound.img
cp build/shell.img "$system_img"
"$disk" "$system_img" put build/dsp-client /CHECK
python3 - "$scratch" <<'PY'
from pathlib import Path
import sys
import zlib

# Separate CRC rejection from illegal instruction rejection with a valid CRC.
data = bytearray(Path("build/TONE.DSP").read_bytes())
data[35] = 0xfc
Path(sys.argv[1], "BAD").write_bytes(data)
data[28:32] = zlib.crc32(data[:28] + data[32:]).to_bytes(4, "little")
Path(sys.argv[1], "OP").write_bytes(data)
PY
"$disk" "$system_img" put "$scratch/BAD" /BAD
"$disk" "$system_img" put "$scratch/OP" /OP
INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"dsp-test","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'
STEP_CLOCKS=18000000
GRAPHICS_ARGS='--graphics v2'
. tests/integration/kernel/session.sh

start dsp
cmd 'dsp info'
cmd 'dsp load /sys/sound/tone.dsp' 45000000
cmd 'dsp play'
call sound_measure '{"clocks":1600000}'
keys 'q'
clocks 10000000
call sound_measure '{"clocks":160000}'
cmd 'dsp load /bad' 40000000
cmd 'dsp load /op' 40000000
cmd 'dsp info'
cmd 'run /check' 48000000
call sound_measure '{"clocks":160000}'
cmd 'run /check' 48000000
cmd 'dsp load /sys/sound/echo.dsp' 120000000
cmd 'dsp play'
call sound_measure '{"clocks":6400000}'
keys 'q'
clocks 10000000
cmd 'dsp info'
cmd 'dsp drop'
cmd 'dsp info'
finish
expect 1 '/> dsp info' '.[0] | startswith("DSP v2  44100 Hz  generation 0")'
expect 2 '/> dsp load /sys/sound/tone.dsp' '.[0] == "Installed DSP generation 1."'
expect 3 '/> dsp play' '.[0] | startswith("Playing generation 1.")'
expect 4 '/> dsp load /bad' '.[0] == "Invalid DSP image."'
expect 5 '/> dsp load /op' '.[0] == "Invalid DSP image."'
expect 6 '/> dsp info' '.[1] | contains("544f4e01")'
expect 7 '/> run /check' '.[0] == "exit 77"'
expect 8 '/> run /check' '.[0] == "exit 77"'
expect 9 '/> dsp load /sys/sound/echo.dsp' '.[0] == "Installed DSP generation 2."'
expect 10 '/> dsp play' '.[0] | startswith("Playing generation 2.")'
expect 11 '/> dsp info' '.[3] | contains("last issues 76  peak 76  fault 00000000")'
expect 12 '/> dsp drop' '.[0] == "DSP patch dropped."'
expect 13 '/> dsp info' '.[1] == "No DSP patch installed."'
jq -se '
    map(select(.id >= 2001 and .id <= 2004) | .result.structuredContent) as $audio |
    ($audio[0] | .peak_left > 8000 and .peak_left == .peak_right) and
    ($audio[1].nonsilent_frames == 0 and $audio[2].nonsilent_frames == 0) and
    ($audio[3] | .peak_left > 11000 and .peak_left == .peak_right)
' "$out" >/dev/null || fail "unexpected stereo level or task cleanup"
GRAPHICS_ARGS='--graphics emulator_2'
start previous
cmd 'dsp info'
cmd 'dsp info /sys/sound/tone.dsp' 45000000
finish
expect 1 '/> dsp info' '.[0] | contains("DSP unavailable")'
expect 2 '/> dsp info /sys/sound/tone.dsp' '.[0] | contains("544f4e01")'
echo "PASS compact DSP shell, v1/v2 stereo, claim, PCM, live edits, cleanup and unsupported machine"
