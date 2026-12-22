#!/bin/sh
# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
# Compare the documented ports with Icarus's elaborated port_info records.
set -eu
tests=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
fpga=$(dirname "$tests")
contract="$fpga/../archive/adr/0043-copy-only-fpga.md"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export LC_ALL=C

awk -F '|' '
    /^### `cons32_single_/ { module = $0; sub(/^### `/, "", module); sub(/`$/, "", module); next }
    /^#/ { module = "" }
    module && /^\*\*[0-9]+ input bits and [0-9]+ output bits\.\*\*/ {
        line = $0
        sub(/^\*\*/, "", line)
        split(line, words, " ")
        print module, "TOTAL", words[1], words[5]
    }
    module && /^\| (Input|Output|Inout) \|/ {
        n = split($4, names, "`")
        direction = toupper($2)
        gsub(/ /, "", direction)
        for (i = 2; i < n; i += 2) print module, direction, $3+0, names[i]
    }
' "$contract" > "$work/documented"
sort "$work/documented" > "$work/expected"

iverilog -g2012 -s cons32_single_soc -o "$work/design" \
    "$fpga/io/cons32_single_dma.sv" "$fpga/io/cons32_single_sequencer.sv" \
    "$fpga/processor"/*.sv "$fpga/mister/cons32_download.sv" \
    2>"$work/compile.log" || {
    cat "$work/compile.log" >&2
    exit 1
}
awk '
    /\.scope / {
        split($0, scope, "\"")
        module = scope[4]
    }
    $1 == ".port_info" && module ~ /^cons32_single_(soc|cpu_port|sequencer|dma)$/ {
        gsub(/[";]/, "", $5)
        direction = substr($3,2)
        print module, direction, $4, $5
        totals[module,direction] += $4
        seen[module] = 1
    }
    END {
        for (module in seen) print module, "TOTAL", totals[module,"INPUT"]+0, totals[module,"OUTPUT"]+0
    }
' "$work/design" > "$work/elaborated"
sort "$work/elaborated" > "$work/actual"
test -s "$work/actual"
diff -u "$work/expected" "$work/actual"
echo "COPY SoC, private CPU port and executor match their interface contracts"
