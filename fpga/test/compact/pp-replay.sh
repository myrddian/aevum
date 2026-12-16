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
replay() {
    name=$1
    shift
    if [ "${PP_CACHE_STUDY:-0}" = 1 ] && [ "$name" != products ] && [ "${name#wide}" = "$name" ]; then
        "sim$count/Vpp_replay_test" "+$name" "$@" +sectors=sectors.hex
        python3 -B "$tests/cache_study.py" sectors.hex
    else
        "sim$count/Vpp_replay_test" "+$name" "$@"
    fi
}
mv gfx/v2_review_pkg.sv .
sed -i "s/vr_ddr_bridge u_ddr_bridge/vr_ddr_bridge #(.CLEAR_LAST(21'd31)) u_ddr_bridge/" gfx/v2_review.sv
for count in ${PP_CONTEXTS:-8 12}; do
    case "$count" in 8|12) ;; *) exit 2 ;; esac
    flag=
    if [ "$count" = 8 ]; then flag=-DPP_EIGHT; fi
    if [ "${PP_FOLDED:-0}" = 1 ]; then flag="$flag -DPP_FOLDED"; fi
    verilator --binary --timing --assert --top-module pp_replay_test -j 4 -Wno-fatal -Werror-UNOPTFLAT \
        $flag --Mdir "sim$count" -Igfx -Wno-WIDTH v2_review_pkg.sv gfx/*.sv "$tests/pp_replay_test.sv"
    for mode in gravity gravity_native; do
        "$root/build/pp-replay" "$mode" "$root/build/GRAV.DAT" > replay.hex
        printf '%s groups %s ' "$count" "$mode"
        "sim$count/Vpp_replay_test" "+$mode"
        if [ "${PP_JITTER:-0}" = 1 ]; then
            printf '%s groups %s jitter ' "$count" "$mode"
            "sim$count/Vpp_replay_test" "+$mode" +jitter
        fi
        if [ "$mode" = gravity ]; then
            tail -n 17408 replay.hex > gravity.hex
        else
            tail -n 17408 replay.hex | cmp gravity.hex -
        fi
    done
    "$root/build/pp-replay" title "$root/build/GLOW.DAT" > replay.hex
    printf '%s groups title ' "$count"
    replay title
    "$root/build/pp-replay" zero "$root/build/GLOW.DAT" > zero.hex
    "$root/build/pp-replay" solid "$root/build/GLOW.DAT" > replay.hex
    # Descriptors and list differ. Check that every pixel is unchanged.
    tail -n 76800 zero.hex > expected.hex
    tail -n 76800 replay.hex | cmp expected.hex -
    printf '%s groups solid ' "$count"
    replay title +solid
    for shader in products wide wide8s wide16s wide32 chrome velvet stagger; do
        "$root/build/pp-replay" "$shader" > replay.hex
        printf '%s groups %s ' "$count" "$shader"
        replay "$shader"
    done
done
