#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Usage: boot_config.sh MCP KERNEL.c32n DISK-TOOL SYSTEM-IMG
# Session boot (spec/abi/kernel-v1.md#session): KernelMain runs the program that /SYS/BOOT.CFG names
# and falls back to /BIN/SHELL, with one line saying why, when the file or the program is
# missing or the program keeps ending at once. It also runs the service that the file names, beside
# the session and without console input.
set -eu

mcp=$1
kernel=$2
disk_tool=$3
system_img=$4
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM

INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"boot-config-test","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'
STEP_CLOCKS=5000000
ECHO_CLOCKS=30000000
GREETING='AEVUM shell. Type help for the commands.'
WORKSPACE='boot: guest workspace interface ready'
LAUNCH_SHELL='boot: launching /BIN/SHELL'

# shellcheck source=tests/integration/kernel/session.sh
. "$(dirname "$0")/session.sh"

# image NAME TEXT: a copy of the system disk whose /SYS/BOOT.CFG holds TEXT (printf format), or
# has none when TEXT is "-".
image() {
    cp "$system_img" "$scratch/$1.img"
    "$disk_tool" "$scratch/$1.img" rm /SYS/BOOT.CFG
    if [ "$2" != "-" ]; then
        # shellcheck disable=SC2059
        printf "$2" >"$scratch/$1.cfg"
        "$disk_tool" "$scratch/$1.img" put "$scratch/$1.cfg" /SYS/BOOT.CFG
    fi
}

# expect_count STEP COUNT TEXT: COUNT lines of step STEP's screen hold TEXT. A service prints from a
# task of its own, so its lines can come anywhere, after the shell's prompt too.
expect_count() {
    jq -e -s --argjson n "$1" --argjson count "$2" --arg text "$3" '
        map(select(.id == 1000 + $n))[0].result.structuredContent.lines |
        map(select(contains($text))) | length == $count
    ' "$out" >/dev/null ||
        fail "step $1, not $2 of '$3': $(jq -s -c "map(select(.id == 1000 + $1))[0].result.structuredContent.lines" "$out")"
}

# The system disk names the shell, and boots as it always did.
"$disk_tool" "$system_img" get /SYS/BOOT.CFG "$scratch/system.cfg"
[ "$(cat "$scratch/system.cfg")" = "SESSION=/BIN/SHELL
SERVICE=/BIN/OBJSERV
DESKTOP=ON
THEME=FRIENDLY
TERM=ON" ] ||
    fail "unexpected system disk boot configuration: $(cat "$scratch/system.cfg")"
start shell
screen
finish
expect_lines 1 'boot: starting session' '/>' "$WORKSPACE" "$LAUNCH_SHELL" "$GREETING"

# A session that ends at once is run five times, with the backoff, and then the shell runs.
image hello 'SESSION=/BIN/TST/HELLO\n'
start hello
clocks "$BOOT_CLOCKS"
clocks "$BOOT_CLOCKS"
screen
cmd 'help'
finish "$scratch/hello.img"
hello='HELLO from HolyC32'
expect_lines 1 'boot: launching /BIN/TST/HELLO' '/>' "$hello" "$hello" "$hello" "$hello" "$hello" \
    "session: /BIN/TST/HELLO quit within a second 5 times; running /BIN/SHELL" "$GREETING"
expect 2 '/> help' '.[0] == "Commands:"'

# Without /SYS/BOOT.CFG the shell runs.
image missing -
start missing
screen
finish "$scratch/missing.img"
expect_lines 1 'boot: starting session' '/>' "session: no /SYS/BOOT.CFG; running /BIN/SHELL" \
    "$WORKSPACE" "$LAUNCH_SHELL" "$GREETING"

# A session that is not on the disk.
image nope 'SESSION=/BIN/NOPE\n'
start nope
screen
finish "$scratch/nope.img"
expect_lines 1 'boot: launching /BIN/NOPE' '/>' "session: no /BIN/NOPE; running /BIN/SHELL" "$GREETING"

# A session that is no program, and one that keeps finding no space (HUGE's heap request does not
# fit the pool), which is tried five times, a second apart, before the shell runs.
image readme 'SESSION=/README.TXT\n'
start readme
screen
finish "$scratch/readme.img"
expect_lines 1 'boot: launching /README.TXT' '/>' "session: /README.TXT did not start, error -9; running /BIN/SHELL" \
    "$GREETING"
image huge 'SESSION=/BIN/TST/HUGE\n'
start huge
clocks "$BOOT_CLOCKS"
clocks "$BOOT_CLOCKS"
screen
finish "$scratch/huge.img"
expect_lines 1 'boot: launching /BIN/TST/HUGE' '/>' "session: /BIN/TST/HUGE did not start, error -3; running /BIN/SHELL" \
    "$GREETING"

# A last line with no newline names the session.
image last 'OTHER=1\nSESSION=/BIN/NOPE'
start last
screen
finish "$scratch/last.img"
expect_lines 1 'boot: launching /BIN/NOPE' '/>' "session: no /BIN/NOPE; running /BIN/SHELL" "$GREETING"

# A path of 256 bytes is too long and names no session.
image long "SESSION=/$(printf '%255s' '' | tr ' ' A)\n"
start long
screen
finish "$scratch/long.img"
expect_lines 1 'boot: starting session' '/>' "session: /SYS/BOOT.CFG names no session; running /BIN/SHELL" \
    "$WORKSPACE" "$LAUNCH_SHELL" "$GREETING"

# A file without a SESSION line, and one whose SESSION is empty.
image none '# no session here\nSHELL=/BIN/SHELL\n'
start none
screen
finish "$scratch/none.img"
expect_lines 1 'boot: starting session' '/>' "session: /SYS/BOOT.CFG names no session; running /BIN/SHELL" \
    "$WORKSPACE" "$LAUNCH_SHELL" "$GREETING"
image empty 'SESSION=\n'
start empty
screen
finish "$scratch/empty.img"
expect_lines 1 'boot: starting session' '/>' "session: /SYS/BOOT.CFG names no session; running /BIN/SHELL" \
    "$WORKSPACE" "$LAUNCH_SHELL" "$GREETING"

# CRLF lines and other lines around SESSION. The session is the home task and gets the input.
image echo '# the session\r\nSESSION=/BIN/TST/ECHO  \r\nOTHER=1\r\n'
start echo
keys 'hi\n'
clocks "$ECHO_CLOCKS"
screen
finish "$scratch/echo.img"
expect_lines 1 'boot: launching /BIN/TST/ECHO' '' "ECHO got 2: hi"

# A service that ends at once is run five times beside the shell, which starts and answers meanwhile.
image service 'SERVICE=/BIN/TST/HELLO\nSESSION=/BIN/SHELL\n'
start service
clocks "$BOOT_CLOCKS"
clocks "$BOOT_CLOCKS"
screen
cmd 'help'
finish "$scratch/service.img"
expect_count 1 5 "$hello"
expect_count 1 1 'service: /BIN/TST/HELLO quit within a second 5 times'
expect_count 1 1 "$GREETING"
expect_count 2 1 'Commands:'

# A service that is not on the disk, and one that is no program: one line says so, and the shell runs.
image noservice 'SERVICE=/BIN/NOPE\nSESSION=/BIN/SHELL\n'
start noservice
screen
finish "$scratch/noservice.img"
expect_count 1 1 'service: no /BIN/NOPE'
expect_count 1 1 "$GREETING"
image badservice 'SERVICE=/README.TXT\nSESSION=/BIN/SHELL\n'
start badservice
screen
finish "$scratch/badservice.img"
expect_count 1 1 'service: /README.TXT did not start, error -9'
expect_count 1 1 "$GREETING"

# An empty SERVICE line names no service, and the boot log is as it is without one.
image emptyservice 'SERVICE=\nSESSION=/BIN/SHELL\n'
start emptyservice
screen
finish "$scratch/emptyservice.img"
expect_lines 1 'boot: starting session' '/>' "$WORKSPACE" "$LAUNCH_SHELL" "$GREETING"
expect_count 1 0 'service:'

# A SERVICE path of 256 bytes is too long and names no service either.
image longservice "SERVICE=/$(printf '%255s' '' | tr ' ' A)\nSESSION=/BIN/SHELL\n"
start longservice
screen
finish "$scratch/longservice.img"
expect_lines 1 'boot: starting session' '/>' "$WORKSPACE" "$LAUNCH_SHELL" "$GREETING"
expect_count 1 0 'service:'

# A service that reads the console waits for ever: the session gets every key.
image input 'SERVICE=/BIN/TST/ECHO\nSESSION=/BIN/SHELL\n'
start input
keys 'help\n'
clocks "$ECHO_CLOCKS"
screen
call task_list
finish "$scratch/input.img"
jq -e -s 'map(select(.id == 2001))[0].result.structuredContent.tasks |
    any(.name == "ECHO" and .state == "blocked")' "$out" >/dev/null || fail "ECHO does not run as the service"
expect_count 1 1 'Commands:'
expect_count 1 0 'ECHO got'

# The service's supervisor, task 2, cannot be killed. The service, task 3, can, and runs again as
# task 5, after the shell's 4.
image kill 'SERVICE=/BIN/TST/ECHO\nSESSION=/BIN/SHELL\n'
start kill
cmd 'kill 2'
cmd 'kill 3'
call task_list
finish "$scratch/kill.img"
expect_lines 1 '/> kill 2' '/>' "error: task 2 is a system task; it cannot be killed"
expect_count 2 1 'killed task 3'
jq -e -s 'map(select(.id == 2001))[0].result.structuredContent.tasks | map([.id, .name]) |
    . == [[0, "idle"], [1, "kernel"], [2, "service"], [4, "SHELL"], [5, "ECHO"]]' "$out" >/dev/null ||
    fail "the killed service did not run again: $(jq -s -c 'map(select(.id == 2001))[0].result' "$out")"

echo "boot config: all tests passed"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
