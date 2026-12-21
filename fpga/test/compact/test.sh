#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

# Run from any directory. --boot exercises production clears and downloads.
set -eu
ulimit -c 0
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$tests/../../.." && pwd)
images=${GUEST_BUILD:-"$root/build"}
boot=${1:-}
case "$boot" in
    ""|--boot|--disk-boot|--profile) ;;
    --ipc|--ipc74|--fixed|--fixed74|--ram32|--mmu|--contention)
        images=$(realpath "$images")
        case "$boot" in
            --ipc*|--contention)
                disks=$(realpath "${IPC_DISKS:?directory of per-session system images}")
                result=$(realpath "${IPC_OUT:?existing output directory}") ;;
        esac
        if [ "$boot" = --ipc74 ] || [ "$boot" = --fixed74 ]; then
            root=$(realpath "${BASELINE:?path to build 74 checkout}")
        fi
        ;;
    *)
        echo "usage: test.sh [--boot|"\
"--disk-boot|--profile|--ipc|--ipc74|--fixed|--fixed74|--ram32|--mmu|--contention]" >&2
        exit 2 ;;
esac
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
python3 -B "$root/fpga/mister/compact.py" "$work"
cd "$work"
mv gfx/v2_review_pkg.sv .
quick_memory() {
    sed -i "s/vr_ddr_bridge u_ddr_bridge/vr_ddr_bridge #(.CLEAR_LAST(21'd31)) u_ddr_bridge/" gfx/v2_review.sv
    sed 's/parameter integer CLEAR_BYTES=.*/parameter integer CLEAR_BYTES=4096) (/' \
        core/memory/cons32_psx_port.sv >cons32_psx_port.sv
    sed "s/16'ha55a/16'h0000/" "$tests/../sdram_chip.sv" >sdram_chip.sv
}
smoke_setup() {
    "$images/cons32-microasm" "$tests/bands.uasm" >bars.uco
    verilator --binary --timing --assert --top-module handoff -j 2 -Wno-WIDTH --Mdir "$work/loader" \
        "$tests/handoff.sv" core/mister/cons32_download.sv core/io/cons32_native_loader.sv \
        core/io/cons32_disk.sv core/io/cons32_disk_slots.sv core/io/cons32_disk_host.sv core/io/cons32_adapter.sv \
        core/io/cons32_adapter_decode.sv core/io/cons32_adapter_reply.sv core/io/cons32_sector_buffer.sv \
        core/io/cons32_io_ram.sv
    for disk in shell system; do
        "$work/loader/Vhandoff" "+kernel=$images/kernel.c32n" "+micro=$images/native-stack-v6.c32u" \
            "+disk=$images/$disk.img"
    done
    quick_memory
}
simulate() {
    variant=$1
    shift
    verilator --binary --timing --assert --top-module compact_test -j 3 -Wno-fatal -Werror-UNOPTFLAT \
        --Mdir "$work/$variant" -I"$tests" -I"$work/gfx" -Icore/sound -Wno-TIMESCALEMOD -Wno-WIDTH "$@" \
        v2_review_pkg.sv gfx/*.sv core/processor/*.sv core/io/*.sv core/sound/*.sv \
        core/memory/cons32_ram_bus.sv core/mister/cons32_machine.sv core/mister/cons32_download.sv \
        core/memory/cons32_psx96.sv cons32_psx_port.sv sdram_chip.sv "$tests/compact_test.sv"
}
if [ "$boot" = --ipc ] || [ "$boot" = --ipc74 ] || [ "$boot" = --fixed ] ||
   [ "$boot" = --fixed74 ] || [ "$boot" = --contention ]; then
    micro="$images/native-stack-v6.c32u"
    # The MMU variant adds the protected entry handlers after the trap fields and in reserved slots.
    # The build 74 and generic CPU simulations cannot decode these words.
    case $(sha256sum "$micro" | cut -d' ' -f1) in
        1ecdc3cf8ebca52283c44e39172ec100699c476f2c7f30255fdf97b8f51ef87a|\
        4c349d86d023db88b7284c728dbc2cc6f70d112719b46a12bbf23acf90d4aa8b) ;;
        fb50fd048408401ce692a96da6b6afb264ef7e90a93fb5ee5f24eddc0487b1ce)
            case "$boot" in
                --ipc|--fixed|--contention) ;;
                *) echo "Protected microcode requires the split CPU" >&2; exit 1 ;;
            esac ;;
        *) echo "Unsupported native handler image for split execution" >&2; exit 1 ;;
    esac
fi
if [ "$boot" = --mmu ]; then
    quick_memory
    for bits in 24 25; do
        verilator --binary --timing --assert --top-module mmu_test -GRAM_BITS="$bits" -j 2 -Werror-UNOPTFLAT \
            --Mdir "$work/unit$bits" core/processor/cons32_mmu.sv "$tests/mmu_test.sv"
        "$work/unit$bits/Vmmu_test"
        verilator --binary --timing --assert --top-module mmu_retain_test -GRAM_BITS="$bits" -j 2 \
            -Werror-UNOPTFLAT --Mdir "$work/retain$bits" core/processor/cons32_mmu.sv "$tests/mmu_retain_test.sv"
        "$work/retain$bits/Vmmu_retain_test"
        simulate "mmu$bits" -DCPU_PROFILE -DTEST_PROTECTION -DCONS32_SPLIT_NATIVE -GRAM_BITS="$bits"
        python3 -B "$tests/mmu_guest.py" "$bits"
        python3 -B "$tests/mmu_resume.py"
        python3 -B "$tests/mmu_restart.py"
        python3 -B "$tests/mmu_blocks.py"
        python3 -B "$tests/mmu_retain.py" "$bits"
        for guest in *.c32n; do
            set --
            case "$guest" in
                disabled.c32n|supervisor-syscall.c32n) set -- +disabled_entry ;;
                stop-*) set -- +expect_stop ;;
                null.c32n) set -- +trace_entry ;;
            esac
            "$work/mmu$bits/Vcompact_test" "$@" +profile_halt=1 "+disk=$images/shell.img" \
                "+micro=$images/native-stack-v6-mmu.c32u" "+kernel=$guest" >protected.log ||
                { tail -12 protected.log; exit 1; }
            # ADR 0069: a fault on the RESUME frame stops with Memory_Error, a nested fault with TRAP 12.
            case "$guest" in
                stop-resume.c32n) grep -q '^STOP fault=7$' protected.log ;;
                stop-nested.c32n) grep -q '^STOP fault=8$' protected.log ;;
                *) grep -q '^HALT tos=00000001' protected.log ;;
            esac
            if [ "$guest" = null.c32n ]; then
                awk -F= '/^LEAVE/ { left = $2 }
                    /^ENTER/ && entered { print "NULL SYSCALL clocks=" $2 - entered " kernel=" $2 - left }
                    /^ENTER/ { entered = $2 }' protected.log
            fi
            if [ "$guest" = retain.c32n ]; then
                walks=$(sed -n 's/^MMU walks //p' protected.log | tr '\n' ' ')
                [ "$walks" = "$(python3 -B "$tests/mmu_retain.py" --walks) " ] ||
                    { echo "retain walks: $walks" >&2; exit 1; }
                echo "MMU walks per residency: $walks"
            fi
            echo "PASS MMU RAM_BITS=$bits $guest"
        done
        # The real kernel with the system call dispatcher runs a protected program (kernel v16).
        # +shell keeps the bench waiting past boot; the kernel halts with 1 when every check passed.
        "$work/mmu$bits/Vcompact_test" +shell +trace_entry +profile_halt=1 "+disk=$images/shell.img" \
            "+micro=$images/native-stack-v6-mmu.c32u" "+kernel=$images/kernel-protected-test.c32n" \
            >protected.log || { grep -v '^LEAVE\|^ENTER' protected.log | tail -12; exit 1; }
        grep -q '^HALT tos=00000001' protected.log
        grep 'TRAP task' protected.log | sed 's/ *$//'
        # The cheapest user round trip is a warm null system call through the dispatcher.
        awk -F= '/^LEAVE/ { left = $2 }
            /^ENTER/ && entered && (!best || $2 - entered < best) { best = $2 - entered; kernel = $2 - left }
            /^ENTER/ { entered = $2; entries++ }
            END { print "PROTECTED user entries=" entries " null syscall clocks=" best " kernel=" kernel }' \
            protected.log
        echo "PASS MMU RAM_BITS=$bits kernel-protected-test"
    done
    exit 0
fi
if [ "$boot" = --contention ]; then
    quick_memory
    simulate ipc -DTEST_IPC -DCONS32_SPLIT_NATIVE -DTEST_CONTENTION -CFLAGS "-march=native" -MAKEFLAGS "OPT_FAST=-O3"
    log="$result/AFTERGLOW-contention.log"
    set -- "+disk=$disks/AFTERGLOW.img" "+micro=$micro" "+kernel=$images/kernel.c32n"
    if [ "${PLAYBACK:-0}" = 1 ]; then set -- "$@" +playback +capture; fi
    "$work/ipc/Vcompact_test" "$@" >"$log" 2>&1
    if [ "${PLAYBACK:-0}" = 1 ]; then cp afterglow.ppm "$result/AFTERGLOW.ppm"; fi
    python3 -B "$tests/contention.py" "$log"
    python3 -B "$tests/fetch_profile.py" "$log"
    exit 0
fi
if [ "$boot" = --ipc ] || [ "$boot" = --ipc74 ]; then
    quick_memory
    version=74
    set -- -DTEST_IPC -CFLAGS "-march=native" -MAKEFLAGS "OPT_FAST=-O3"
    if [ "$boot" = --ipc ]; then
        version=75
        set -- "$@" -DCONS32_SPLIT_NATIVE
    fi
    simulate ipc "$@"
    pids=""
    for job in gui AFTERGLOW COPBLIT2 RAILBALL; do
        set -- "+disk=$disks/$job.img" "+micro=$micro" "+kernel=$images/kernel.c32n"
        if [ "$job" = gui ]; then set -- "$@" +drag; fi
        "$work/ipc/Vcompact_test" "$@" >"$result/$job$version.log" 2>&1 &
        pids="$pids $!"
    done
    failed=0
    for pid in $pids; do wait "$pid" || failed=1; done
    exit "$failed"
fi
if [ "$boot" = --profile ] || [ "$boot" = --fixed ] || [ "$boot" = --fixed74 ] || [ "$boot" = --ram32 ]; then
    quick_memory
    if [ "$boot" = --ram32 ]; then
        simulate profile -DCPU_PROFILE -DCONS32_SPLIT_NATIVE -GRAM_BITS=25
    elif [ "$boot" = --fixed ]; then
        simulate profile -DCPU_PROFILE -DCONS32_SPLIT_NATIVE
    else
        simulate profile -DCPU_PROFILE
    fi
    set -- "+disk=$images/shell.img" "+micro=$images/native-stack-v6.c32u"
    if [ "$boot" != --profile ]; then set -- "$@" +opcounts; fi
    if [ "${TRACE_LDL:-0}" = 1 ]; then set -- "$@" +trace_ldl; fi
    if [ "$boot" = --fixed ] || [ "$boot" = --ram32 ]; then
        (cd "$root" && "$images/cons32cc" --compile-all -nostart "$tests/writeback.c" -o "$work/writeback.c32n")
        "$work/profile/Vcompact_test" "$@" +profile_halt=42 +wb_flush "+kernel=$work/writeback.c32n" >"$work/wb.log" ||
            { tail "$work/wb.log" >&2; exit 1; }
        grep 'PASS dirty handoff' "$work/wb.log" >&2
        # Context 15 must count the timer's 16 MHz edges, also under DMA snoops.
        (cd "$root" && "$images/cons32cc" --compile-all -nostart "$tests/timebase.c" -o "$work/timebase.c32n")
        "$work/profile/Vcompact_test" "$@" +profile_halt=42 "+kernel=$work/timebase.c32n" >"$work/time.log" ||
            { tail "$work/time.log" >&2; exit 1; }
        echo 'PASS edge counter follows the timers' >&2
        if [ "$boot" = --ram32 ]; then
            grep 'PASS 32 MiB' "$work/wb.log" >&2
            exit 0
        fi
    fi
    for job in walk bitmap reloc; do
        result=0
        if [ "$job" = walk ]; then result=1; fi
        for count in 20 220; do
            printf '#define COUNT %su\n#include "cc-%s.c"\n' "$count" "$job" >"$work/program.c"
            (cd "$root" && "$images/cons32cc" --compile-all -nostart -I tools/xchbench \
                "$work/program.c" -o "$work/program.c32n")
            echo "WORKLOAD $job $count"
            "$work/profile/Vcompact_test" "$@" "+profile_halt=$result" "+kernel=$work/program.c32n"
        done
    done
    if [ "$boot" != --profile ]; then
        for job in add compare mul div mix move; do
            for count in 20 220; do
                result=$(python3 -B "$tests/fixed.py" "$job" "$count" "$work/fixed.s32")
                "$images/cons32-native" asm "$work/fixed.s32" >"$work/program.c32n"
                echo "WORKLOAD $job $count"
                "$work/profile/Vcompact_test" "$@" "+profile_halt=$result" "+kernel=$work/program.c32n"
            done
        done
        exit 0
    fi
    echo 'WORKLOAD kernel'
    "$work/profile/Vcompact_test" "$@" +shell "+kernel=$images/kernel.c32n" "+stop=${PROFILE_CLOCKS:-2500000}"
    exit 0
fi
if [ "$boot" = --disk-boot ]; then
    quick_memory
    simulate mounted -DTEST_PROTECTION -DCONS32_SPLIT_NATIVE -DTEST_DISK_BOOT
    cp "$images/shell.img" "$work/boot0.vhd"
    "$images/cons32-disk" "$work/boot0.vhd" put "$images/kernel.o" /KERNEL
    "$work/mounted/Vcompact_test" +shell "+disk=$work/boot0.vhd" \
        "+micro=$images/boot1.rom" "+kernel=$images/boot0.rom"
    exit 0
fi
if [ "$boot" = --boot ]; then
    cp core/memory/cons32_psx_port.sv "$tests/../sdram_chip.sv" .
    simulate cold
    "$work/cold/Vcompact_test" +shell +cold "+disk=$images/shell.img" \
        "+micro=$images/native-stack-v6.c32u" "+kernel=$images/kernel.c32n"
    exit 0
fi
smoke_setup
simulate bands -DTEST_BANDS
"$work/bands/Vcompact_test"
simulate shell
cp "$images/shell.img" "$work/probe.img"
"$images/cons32-disk" "$work/probe.img" put "$images/compact-probe" /BIN/PROBE
"$work/shell/Vcompact_test" +shell +probe "+disk=$work/probe.img" "+micro=$images/native-stack-v6.c32u" \
    "+kernel=$images/kernel.c32n"
