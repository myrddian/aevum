# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Both ways to start Logo use one private image. Keep it outside build/ so
# a clean build cannot erase a child's work.
set -eu
umask 077
mode=$1
case "$mode" in
    studio|gui) ;;
    *) exit 2 ;;
esac

home=${LOGO_HOME:-"$HOME/.aevum/logo"}
mkdir -p "$home"
home=$(cd "$home" && pwd)
if [ -e "$home/v1.img" ]; then
    echo "$home/v1.img is an older Logo disk that is no longer opened." >&2
    echo "It has been left as it is." >&2
fi
disk="$home/v2.img"
lock="$disk.lock"
if ! mkdir "$lock" 2>/dev/null; then
    echo "Cannot lock $disk. Close the other Logo session first." >&2
    if [ -d "$lock" ]; then
        echo "If no Logo session is open, remove the folder $lock." >&2
    fi
    exit 1
fi
trap 'rm -f "$lock/new.img" "$lock/boot.cfg" "$lock/current.cfg"; rmdir "$lock"' EXIT
trap 'exit 1' HUP INT TERM
if [ ! -f "$disk" ]; then
    cp build/system-v2.img "$lock/new.img"
    mv "$lock/new.img" "$disk"
fi
if [ "$mode" = gui ]; then
    printf 'SESSION=/BIN/GUI\nUSER=USER\nTHEME=FRIENDLY\n' >"$lock/boot.cfg"
else
    printf 'SESSION=/BIN/LOGO\n' >"$lock/boot.cfg"
fi
build/aevum-disk "$disk" get /SYS/BOOT.CFG "$lock/current.cfg"
if ! cmp -s "$lock/current.cfg" "$lock/boot.cfg"; then
    cp "$disk" "$lock/new.img"
    build/aevum-disk "$lock/new.img" write "$lock/boot.cfg" /SYS/BOOT.CFG
    mv "$lock/new.img" "$disk"
fi
echo "Logo personal disk: $disk"
if [ "${2:-}" != "--prepare" ]; then
    build/aevum-desktop --graphics v2 --disk "$disk" build/kernel.c32n
fi

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
