#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# The protected guests of fpga/test/compact/test.sh --mmu on the C reference model, with the
# RTL bench's pass conditions: HALT tos=00000001 live=1, STOP fault=7 for stop-resume and 8 for
# stop-nested, no privilege change and no walk for disabled and supervisor-syscall, otherwise user
# mode, a trap and a walk, ending in supervisor mode. The retain guest's page-table reads per
# user residency must equal the RTL's. The default Graphics V2 machine has 16 MiB, so the 32 MiB
# runs use Graphics V1. Neither graphics device takes part.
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

# A snapshot taken three edges into the third user residency of the retain guest is format v22
# and resumes to the same result. Only Graphics V1 machines save snapshots.
check_snapshot() {
    log=$1
    enter=$(sed -n 's/^ENTER clock=//p' "$log" | sed -n 3p)
    "$monitor" --graphics emulator_1 --ram-mib 32 --disk "$disk" --disk-volatile --native retain.c32n \
        --mmu "$handlers" --max-clocks $((enter + 3)) --save "$work/retain.snap" >"$work/save.log" 2>&1 || true
    grep -q '^MMU user=1 trap=1 walks=[1-9][0-9]* user_at_end=1$' "$work/save.log" ||
        { fail 25 snapshot "not saved in user mode"; return; }
    [ "$(od -An -tx1 -j4 -N1 "$work/retain.snap" | tr -d ' ')" = 16 ] || { fail 25 snapshot "not format v22"; return; }
    "$monitor" --ram-mib 32 --restore "$work/retain.snap" --max-clocks 1000000 >"$work/restore.log" 2>&1 ||
        { fail 25 snapshot "restore failed"; tail -3 "$work/restore.log" >&2; return; }
    grep -q "^Halted" "$work/restore.log" && grep -q "TOS=00000001$" "$work/restore.log" ||
        { fail 25 snapshot "restored run did not halt with 1"; return; }
    echo "PASS MMU model snapshot v22 in user mode"
}

for bits in 24 25; do
    mkdir "$work/$bits"
    cd "$work/$bits"
    python3 -B "$guests/mmu_guest.py" "$bits"
    python3 -B "$guests/mmu_resume.py"
    python3 -B "$guests/mmu_restart.py"
    python3 -B "$guests/mmu_blocks.py"
    python3 -B "$guests/mmu_retain.py" "$bits"
    graphics=
    [ "$bits" -eq 24 ] || graphics='--graphics emulator_1'
    for guest in *.c32n; do
        log="$work/$bits/${guest%.c32n}.log"
        # shellcheck disable=SC2086
        "$monitor" $graphics --ram-mib $((1 << (bits - 20))) --disk "$disk" --disk-volatile \
            --native "$guest" --mmu "$handlers" >"$log" 2>&1 || true
        check_guest "$bits" "$guest" "$log"
        [ "$bits" -eq 24 ] || [ "$guest" != retain.c32n ] || check_snapshot "$log"
        [ "$failures" -eq 0 ] || tail -12 "$log" >&2
    done
    cd - >/dev/null
done
[ "$failures" -eq 0 ] || { echo "$failures protected guest(s) failed" >&2; exit 1; }
