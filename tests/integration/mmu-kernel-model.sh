#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# The protected test kernel (tests/kernel/protected, spec/abi/kernel-v16.md) on the C reference
# model, as fpga/test/compact/test.sh --mmu runs it on the RTL: the real kernel boots, runs its
# protected program in the fault mode and then the full mode, and halts with TOS 1 when every check
# passed. The run must enter user mode, trap, walk and end in supervisor mode. The cheapest user
# round trip, a warm system call through the dispatcher, is printed; the model's clocks differ
# from the RTL's. The 32 MiB run uses Graphics V1, as mmu-model.sh does.
# usage: sh mmu-kernel-model.sh MONITOR HANDLERS.c32u KERNEL.c32n DISK.img
set -eu

monitor=$(realpath "$1")
handlers=$(realpath "$2")
kernel=$(realpath "$3")
disk=$(realpath "$4")
log=$(mktemp)
text=$(mktemp)
trap 'rm -f "$log" "$text"' EXIT

for ram in 16 32; do
    graphics=
    [ "$ram" -eq 16 ] || graphics='--graphics emulator_1'
    # shellcheck disable=SC2086
    "$monitor" $graphics --ram-mib "$ram" --disk "$disk" --disk-volatile --native "$kernel" \
        --mmu "$handlers" --text "$text" >"$log" 2>&1 || true
    if ! grep -q '^HALT tos=00000001 live=1$' "$log" ||
        ! grep -q '^MMU user=1 trap=1 walks=[1-9][0-9]* user_at_end=0$' "$log" ||
        ! grep -q '^protected: file writes checked' "$text" ||  # the model's disk takes writes
        { [ -z "$graphics" ] && ! grep -q '^protected: graphics checked' "$text"; }; then  # V2
        grep -v '^LEAVE\|^ENTER\|^MMU walks' "$log" | tail -12 >&2
        echo "FAIL MMU model ${ram} MiB kernel-protected-test" >&2
        exit 1
    fi
    awk -F'[= ]' '/^LEAVE/ { left = $3 }
        /^ENTER/ && entered && (!best || $3 - entered < best) { best = $3 - entered; kernel = $3 - left }
        /^ENTER/ { entered = $3; entries++ }
        END { print "PROTECTED user entries=" entries " null syscall clocks=" best " kernel=" kernel }' "$log"
    echo "PASS MMU model ${ram} MiB kernel-protected-test"
done
