#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Sourced by graphics.sh. Capture each published list while its guest waits in GetChar.
echo 'device op size edges pixels/edge'
build/cons32-videobench --transfers
start video
keys 'run /BIN/GB\n'
clocks "$STEP_CLOCKS"
for sample in $(seq 26); do
    screen
    call gfx_timeline
    if [ "$sample" -gt 24 ]; then
        call gfx_timeline_detail '{"event":3,"count":3}'
    fi
    keys 'x'
    clocks 3000000
done
screen
finish
# The uniform backdrop takes the same PP cycles per four-pixel group across all
# 480 rows. The first GROUP span gives those cycles in quarter edges.
jq -ers '
    def results($low; $high):
        [.[] | select(.id > $low and .id < $high) | .result.structuredContent];
    results(1000; 2000) as $screens |
    results(2000; 3000) as $calls |
    ($calls | map(select(has("summary")))) as $frames |
    ($calls | map(select(has("spans")))) as $details |
    if ($screens[-1].lines | index("gb end 0")) == null then
        error("video probe incomplete: \($screens[-1].lines)")
    else . end |
    range(0;26) as $i |
    ([$screens[$i].lines[] | select(startswith("gb frame "))][-1] | split(" ") |
        .[2:] | map(tonumber)) as [$stamp,$w,$h,$cost] |
    $frames[$i] as $tl |
    if $tl.summary.cost != $cost then error("stale timeline at fence \($stamp)") else . end |
    if $i < 24 then
        $tl.events[1] as $cmd |
        (if $cmd.opcode == "LINE" then $w else $w * $h end) as $pixels |
        ["emulator_2",$cmd.opcode,"\($w)x\($h)",$cost,($pixels / $cost),$cmd.duration,$tl.summary.memory_edges]
    else
        ($details[$i-24].spans[2] | if .kind == "GROUP" then .duration_q
            else error("missing PP group span") end) as $group |
        [$tl.events[] | select(.opcode == "DRAW").duration] as $draw |
        [$tl.events[] | select(.opcode == "ENDB").duration] as $store |
        ["emulator_2","BANDS",$h,($draw|length),$cost,($group * ($w / 4) * 480 / 4),
         $draw[0],$store[0],($draw|add),($store|add),$tl.summary.memory_edges]
    end | @tsv' "$out" >"$scratch/video"
echo 'device op size frame pixels/edge command memory'
awk '$2 != "BANDS" {printf "%s %s %s %d %.6f %d %d\n",$1,$2,$3,$4,$5,$6,$7}' "$scratch/video"
echo 'device op rows bands frame PP draw/band store/band draw store memory'
awk '$2 == "BANDS" {print}' "$scratch/video"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
