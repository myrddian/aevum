#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

set -eu

trace=$("$1" "$2")
printf '%s\n' "$trace" | grep -Fx 'clock 05  BUS Write [00000004] lanes=F data=FFFFFFFF WAIT' >/dev/null
printf '%s\n' "$trace" | grep -Fx 'clock 06  BUS Write [00000004] lanes=F data=FFFFFFFF READY' >/dev/null
printf '%s\n' "$trace" | grep -Fx 'clock 08  BUS Write [00000004] lanes=2 data=00000100 WAIT' >/dev/null
printf '%s\n' "$trace" | grep -Fx 'clock 09  BUS Write [00000004] lanes=2 data=00000100 READY' >/dev/null
printf '%s\n' "$trace" | grep -Fx 'clock 11  BUS Read [00000004] lanes=F WAIT' >/dev/null
printf '%s\n' "$trace" | grep -Fx 'clock 12  BUS Read [00000004] lanes=F READY data=FFFF01FF' >/dev/null
printf '%s\n' "$trace" | grep -Fx 'Halted at uPC=005 after 13 clocks   A0=4 A1=0 A2=4294902271 M0=4294967295 M1=0' >/dev/null

# Stopped after five clocks, the first store is still waiting for the bus.
partial=$("$1" --clocks 5 "$2")
printf '%s\n' "$partial" | grep -F 'Bus_Wait at uPC=002 after 5 clocks' >/dev/null

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
