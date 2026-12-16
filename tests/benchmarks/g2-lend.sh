#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Sourced by graphics.sh. Same Ctrl+Alt+F12 sequence as kernel/lend.sh. Record the
# injection edge separately so the borrowed program's idle time is outside the hold.
start lend
keys 'run /BIN/GB\n'
clocks 150000000
call crash_report
for code in 224 226 69; do
    push $((16842752 + code))
done
for code in 69 226 224; do
    push $((16777216 + code))
done
clocks 30000000
screen
call frame_read '{"x":48,"y":38,"w":4,"h":1,"layer":"raster"}'
finish
rows emulator_2 >"$scratch/times"
key=$(jq -r 'select(.id == 2001).result.structuredContent.cpu.clocks' "$out")
pixels=$(jq -r 'select(.id == 2002).result.structuredContent.rows[0]' "$out")
awk -v key="$key" '
    $2 == "lend" { start=$3; lent=$4; held=$5; bind=$6 }
    $2 == "resume" { resume=$3; resumed=$4 }
    $2 == "borrow" { borrow=$3; opened=$4; first=$5 }
    $2 == "redraw" { lost=$3; restored=$4; done=$5; cost=$6 }
    END {
        if (!start || !resume || !borrow || !lost || !key || first > key) exit 1
        print "emulator_2 lend to event", lent-start, "borrower open", opened-borrow, "lend to picture", first-start
        print "emulator_2 hold", held-key, "bind cost", bind, "lender restore", resume-held
        print "emulator_2 resume", resumed-resume, "borrower restore", restored-lost, "redraw", done-restored
        print "emulator_2 resume to picture", done-resume, "hold to picture", done-key, "redraw cost", cost
    }' "$scratch/times" || fail "incomplete lend timing at $key: $(cat "$scratch/times")"
echo "emulator_2 resumed icon pixels $pixels"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
