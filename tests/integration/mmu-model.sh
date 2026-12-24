#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# The protected guests of fpga/test/compact/test.sh --mmu on the C reference model, with the
# RTL bench's pass conditions: HALT tos=00000001 live=1, STOP fault=7 for stop-resume and 8 for
# stop-nested, no privilege change and no walk for disabled and supervisor-syscall, otherwise user
# mode, a trap and a walk, ending in supervisor mode. The retain guest's page-table reads per
# user residency must equal the RTL's. Each guest runs on both RAM sizes a V2 machine takes, 16 and
# 32 MiB. The graphics device takes no part.
# usage: sh mmu-model.sh MONITOR HANDLERS.c32u DISK.img
set -eu

monitor=$(realpath "$1")
handlers=$(realpath "$2")
disk=$(realpath "$3")
guests=$(realpath fpga/test/compact)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failures=0

fail() {
    echo "FAIL MMU model RAM_BITS=$1 $2: $3" >&2
    failures=$((failures + 1))
}

check_guest() {
    bits=$1 guest=$2 log=$3
    summary=$(sed -n 's/^MMU user=//p' "$log")
    case "$guest" in
        stop-resume.c32n) grep -q '^STOP fault=7$' "$log" || { fail "$bits" "$guest" "no STOP fault=7"; return; } ;;
        stop-nested.c32n) grep -q '^STOP fault=8$' "$log" || { fail "$bits" "$guest" "no STOP fault=8"; return; } ;;
        *) grep -q '^HALT tos=00000001 live=1$' "$log" || { fail "$bits" "$guest" "no HALT tos=00000001 live=1"; return; } ;;
    esac
    case "$guest" in
        disabled.c32n | supervisor-syscall.c32n) expect='0 trap=0 walks=0 user_at_end=0' ;;
        *) expect='1 trap=1 walks=[1-9][0-9]* user_at_end=0' ;;
    esac
    printf '%s\n' "$summary" | grep -qx "$expect" || { fail "$bits" "$guest" "observed user=$summary"; return; }
    if [ "$guest" = retain.c32n ]; then
        walks=$(sed -n 's/^MMU walks //p' "$log" | tr '\n' ' ')
        want="$(python3 -B "$guests/mmu_retain.py" --walks) "
        [ "$walks" = "$want" ] || { fail "$bits" "$guest" "walks per residency $walks, RTL $want"; return; }
        echo "MMU walks per residency: $walks"
    fi
    if [ "$guest" = null.c32n ]; then
        awk -F'[= ]' '/^LEAVE/ { left = $3 }
            /^ENTER/ && entered { print "NULL SYSCALL clocks=" $3 - entered " kernel=" $3 - left }
            /^ENTER/ { entered = $3 }' "$log"
    fi
    echo "PASS MMU model RAM_BITS=$bits $guest"
}

for bits in 24 25; do
    mkdir "$work/$bits"
    cd "$work/$bits"
    python3 -B "$guests/mmu_guest.py" "$bits"
    python3 -B "$guests/mmu_resume.py"
    python3 -B "$guests/mmu_restart.py"
    python3 -B "$guests/mmu_blocks.py"
    python3 -B "$guests/mmu_retain.py" "$bits"
    for guest in *.c32n; do
        log="$work/$bits/${guest%.c32n}.log"
        "$monitor" --ram-mib $((1 << (bits - 20))) --disk "$disk" --disk-volatile \
            --native "$guest" --mmu "$handlers" >"$log" 2>&1 || true
        check_guest "$bits" "$guest" "$log"
        [ "$failures" -eq 0 ] || tail -12 "$log" >&2
    done
    cd - >/dev/null
done
[ "$failures" -eq 0 ] || { echo "$failures protected guest(s) failed" >&2; exit 1; }
