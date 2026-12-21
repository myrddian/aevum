#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Verify a split boot and run FSCK through the protected DiskRead service.
set -eu
mcp=$1
kernel=$2
disk_tool=$3
system_img=$4
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' HUP INT TERM
INIT='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"mounted-volumes","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}'

STEP_CLOCKS=20000000
. "$(dirname "$0")/session.sh"

cp "$5" "$scratch/boot.img"
cp "$system_img" "$scratch/system.img"
cp "$6" "$scratch/user.img"
"$disk_tool" "$scratch/boot.img" put "$7" /KERNEL.OLD
"$disk_tool" "$scratch/boot.img" rm /KERNEL
printf 'bad kernel' >"$scratch/bad"
"$disk_tool" "$scratch/boot.img" put "$scratch/bad" /KERNEL
GRAPHICS_ARGS="--graphics emulator_2 --disk 1=$scratch/system.img --disk 2=$scratch/user.img"
start volumes 130000000
screen
cmd 'run FSCK 0' 70000000
cmd 'run FSCK 1' 70000000
cmd 'run FSCK 2' 70000000
cmd 'mkdir /HOME/TESTDIR'
cmd 'cd /HOME/TESTDIR'
cmd 'cd ../..'
cmd 'mkdir /BOOT/TEMP'
cmd 'mkdir /SYS/TEMP'
finish "$scratch/boot.img" "$scratch/out.img"
expect_lines 2 '/> run FSCK 0' '/>' "fsck: 0 problems" "exit 0"
expect_lines 3 '/> run FSCK 1' '/>' "fsck: 0 problems" "exit 0"
expect_lines 4 '/> run FSCK 2' '/>' "fsck: 0 problems" "exit 0"
expect_lines 5 '/> mkdir /HOME/TESTDIR' '/>'
expect_lines 6 '/> cd /HOME/TESTDIR' '/HOME/TESTDIR>'
expect_lines 7 '/HOME/TESTDIR> cd ../..' '/>'
expect_lines 8 '/> mkdir /BOOT/TEMP' '/>'
expect_lines 9 '/> mkdir /SYS/TEMP' '/>'
"$disk_tool" "$scratch/out.img" ls / | grep -q '^TEMP[[:space:]/]'
"$disk_tool" "$scratch/system.img" ls /SYS | grep -q '^TEMP[[:space:]/]'
"$disk_tool" "$scratch/user.img" ls / | grep -q '^TESTDIR[[:space:]/]'
echo "volumes: kernel fallback, protected FSCK on three disks, mount roots and writes passed"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
