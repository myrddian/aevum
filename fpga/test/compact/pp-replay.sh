#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

set -eu
ulimit -c 0
root=$PWD
tests="$root/fpga/test/compact"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
python3 -B fpga/mister/compact.py "$work"
cd "$work"
mv gfx/v2_review_pkg.sv .
sed -i "s/vr_ddr_bridge u_ddr_bridge/vr_ddr_bridge #(.CLEAR_LAST(21'd31)) u_ddr_bridge/" gfx/v2_review.sv
for count in 8 12; do
    flag=
    if [ "$count" = 8 ]; then flag=-DPP_EIGHT; fi
    verilator --binary --timing --assert --top-module pp_replay_test -j 4 -Wno-fatal -Werror-UNOPTFLAT \
        $flag --Mdir "sim$count" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/pp_replay_test.sv"
    "$root/build/pp-replay" title "$root/build/GLOW.DAT" > replay.hex
    printf '%s groups title ' "$count"
    "sim$count/Vpp_replay_test" +title
    "$root/build/pp-replay" zero "$root/build/GLOW.DAT" > zero.hex
    "$root/build/pp-replay" solid "$root/build/GLOW.DAT" > replay.hex
    # Descriptors and list differ. Check that every pixel is unchanged.
    tail -n 76800 zero.hex > expected.hex
    tail -n 76800 replay.hex | cmp expected.hex -
    printf '%s groups solid ' "$count"
    "sim$count/Vpp_replay_test" +title +solid
    for shader in products chrome velvet stagger; do
        "$root/build/pp-replay" "$shader" > replay.hex
        printf '%s groups %s ' "$count" "$shader"
        "sim$count/Vpp_replay_test" "+$shader"
    done
done
