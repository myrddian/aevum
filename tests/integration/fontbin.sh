#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Usage: fontbin.sh FONTGEN FONT.txt FONT.bin SMOOTH.txt SMOOTH.bin SMOOTH.h
# The binary font is 256 glyphs of 16 rows, one byte per row with bit 7 leftmost.
# The smooth font is 256 glyphs of 16 rows of 4 bytes, one 4 bpp coverage nibble per pixel, the even
# pixel in the low nibble.
set -eu
fontgen=$1
source=$2
binary=$3
smooth_source=$4
smooth_binary=$5
smooth_header=$6

size=$(wc -c < "$binary" | tr -d ' ')
[ "$size" -eq 4096 ] || { echo "font8x16.bin is $size bytes, expected 4096" >&2; exit 1; }

# Glyph 'A' (0x41) lives at offset 65 * 16.
want=$(awk '
	/^41$/ { on = 1; next }
	on && n < 16 {
		v = 0
		for (i = 1; i <= 8; i++) v = v * 2 + (substr($0, i, 1) == "#")
		printf "%02x", v
		n++
	}' "$source")
got=$(od -An -tx1 -j 1040 -N 16 "$binary" | tr -d ' \n')
[ "$got" = "$want" ] || { echo "glyph A differs: $got vs $want" >&2; exit 1; }
"$fontgen" --bin "$source" | cmp - "$binary"

size=$(wc -c < "$smooth_binary" | tr -d ' ')
[ "$size" -eq 16384 ] || { echo "font8x16_smooth.bin is $size bytes, expected 16384" >&2; exit 1; }

# Glyph 'A' (0x41) is 64 bytes at offset 65 * 64: it needs full and partial coverage.
od -An -v -tx1 -j 4160 -N 64 "$smooth_binary" | tr -d ' \n' | fold -w1 | awk '
	{ n = index("0123456789abcdef", $0) - 1; if (n == 15) full = 1; else if (n > 0) partial = 1 }
	END { exit !(full && partial) }' ||
	{ echo "smooth glyph A needs a coverage-15 and a partial pixel" >&2; exit 1; }

# The space (0x20) is blank.
[ "$(od -An -v -tx1 -j 2048 -N 64 "$smooth_binary" | tr -d ' \n' | tr -d 0)" = "" ] ||
	{ echo "smooth glyph 0x20 is not blank" >&2; exit 1; }

"$fontgen" --smooth --bin "$smooth_source" | cmp - "$smooth_binary"
"$fontgen" --smooth "$smooth_source" | cmp - "$smooth_header"
# The header lists the same bytes as the binary, one row per line.
od -An -v -tx1 "$smooth_binary" | tr -s ' \n' '\n\n' | grep . > "$smooth_binary.hex"
grep -o '0x[0-9a-f][0-9a-f]' "$smooth_header" | sed 's/0x//' | cmp - "$smooth_binary.hex"
rm -f "$smooth_binary.hex"
echo "fontbin ok"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
