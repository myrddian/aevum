#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Enforce the size limits in docs/coding-standard.md.
# Usage: sh scripts/check-structure.sh [ROOT]
# Exits 1 when a hard limit is exceeded. Soft limits only print warnings.

root=${1:-.}
cd "$root" || exit 2

FILE_SOFT=400
FILE_HARD=450
FUNC_SOFT=60
FUNC_HARD=100
LINE_HARD=120
# HDL files whose procedural blocks the standard exempts from FUNC_HARD until a refit splits them.
BLOCK_EXEMPT="fpga/memory/compact/cons32_psx96.sv fpga/processor/compact/cons32_csc.sv"
# HDL files the standard exempts from FILE_HARD until a refit splits them.
FILE_EXEMPT="fpga/processor/compact/cons32_cpu.sv"

files=$(find hardware simulator microcode native toolchain mcp compiler kernel boot system examples tools tests \
    scripts fpga \( -path 'fpga/sys' -o -path 'fpga/*/sys' \) -prune -o -type f \
    \( -name '*.c' -o -name '*.h' -o -name '*.HC' -o -name '*.odin' -o -name '*.sh' -o -name '*.cpp' \
    -o -name '*.uasm' -o -name '*.s32' -o -name '*.sv' -o -name '*.svh' -o -name '*.v' -o -name '*.vh' \) \
    -print 2>/dev/null | sort)
if [ -z "$files" ]; then
    echo "check-structure: no source files found under $root" >&2
    exit 2
fi

# One awk pass reports every file. Function bodies follow the brace rules in the standard:
# C function braces open in column 0 and Odin procedures are declared at top level.
# shellcheck disable=SC2086
awk -v file_soft="$FILE_SOFT" -v file_hard="$FILE_HARD" \
    -v func_soft="$FUNC_SOFT" -v func_hard="$FUNC_HARD" -v line_hard="$LINE_HARD" \
    -v block_exempt="$BLOCK_EXEMPT" -v file_exempt="$FILE_EXEMPT" '
function report(level, message) {
    printf "%s: %s\n", level, message
    if (level == "error") {
        errors++
    } else {
        warnings++
    }
}
function finish_file() {
    if (current == "") {
        return
    }
    if (lines > file_hard && index(" " file_exempt " ", " " current " ")) {
        report("warning", current ": " lines " lines, exempt until a refit splits it")
    } else if (lines > file_hard) {
        report("error", current ": " lines " lines exceeds the " file_hard "-line file limit")
    } else if (lines > file_soft) {
        report("warning", current ": " lines " lines, consider splitting past " file_soft)
    }
}
{ sub(/\r$/, "") }
FNR == 1 {
    finish_file()
    current = FILENAME
    lines = 0
    start = 0
    pending = ""
    is_c = current ~ /\.([ch]|cpp|HC)$/
    is_hdl = current ~ /\.(sv|v)h?$/
    is_odin = current ~ /\.odin$/
}
{
    lines++
    # URLs and test fixtures, such as exact protocol frames, may run long.
    if (length($0) > line_hard && $0 !~ /https?:\/\// && current !~ /^tests\//) {
        report("error", current ":" FNR ": line exceeds " line_hard " columns")
    }
}
is_c && /^[A-Za-z_].*\(/ && $0 !~ /;$/ {
    name = $0
    sub(/\(.*/, "", name)
    sub(/.*[ *]/, "", name)
}
is_c && /^\{/ {
    start = FNR
}
is_odin && /^[A-Za-z_][A-Za-z0-9_]* :: proc/ {
    name = $1
    if ($0 ~ /\{$/) {
        start = FNR
    } else {
        pending = name
    }
}
is_odin && pending != "" && /^\).*\{$/ {
    start = FNR
    pending = ""
}
# HDL blocks use aligned start/end keywords. Single-statement processes need no span.
is_hdl && !start {
    process = $1 ~ /^(always|always_ff|always_comb|always_latch|initial)$/
    header = $0
    sub(/[[:space:]]*\/\/.*/, "", header)
}
is_hdl && !start && ($1 ~ /^(function|task)$/ ||
    (process && header ~ /[[:space:]]begin([[:space:]]*:[[:space:]]*[[:alnum:]_]+)?[[:space:]]*$/)) {
    start = FNR
    name = $1
    indent = substr($0, 1, match($0, /[^[:space:]]/) - 1)
    closing = (name == "function" || name == "task") ? "end" name : "end"
}
(start && !is_hdl && /^\}/) || (start && is_hdl && $1 == closing && index($0, indent closing) == 1) {
    size = FNR - start + 1
    where = current ":" start
    if (size > func_hard && is_hdl && index(" " block_exempt " ", " " current " ")) {
        report("warning", where ": " name " is " size " lines, exempt until a refit splits it")
    } else if (size > func_hard) {
        report("error", where ": " name " is " size " lines, over the " func_hard "-line limit")
    } else if (size > func_soft) {
        report("warning", where ": " name " is " size " lines, consider splitting past " func_soft)
    }
    start = 0
}
END {
    finish_file()
    printf "check-structure: %d error(s), %d warning(s)\n", errors, warnings
    exit errors > 0
}
' $files

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
