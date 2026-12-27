#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

set -eu

monitor=$1
fixture=$2

result=$("$monitor" --native "$fixture" --max-clocks 20000000)
case $result in
*'Halted at '*' TOS=00000000'*) echo "affine sprite boxes passed" ;;
*)
    printf 'affine sprite box check failed (the case is TOS):\n%s\n' "$result" >&2
    exit 1
    ;;
esac

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
