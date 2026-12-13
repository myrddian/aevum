# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Both boot modes of a graphics version use one private image. Keep it
# outside build/ so a clean build cannot erase a child's work.
set -eu
umask 077
version=$1
mode=$2
case "$version" in
    v1) seed=build/system-v1.img ;;
    v2) seed=build/system-v2.img ;;
    *) exit 2 ;;
esac
case "$mode" in
    studio|gui) ;;
    *) exit 2 ;;
esac

home=${LOGO_HOME:-"$HOME/.cons32/logo"}
mkdir -p "$home"
disk="$home/$version.img"
lock="$disk.lock"
if ! mkdir "$lock" 2>/dev/null; then
    echo "Cannot lock $disk. Close the other Logo session first." >&2
    exit 1
fi
trap 'rm -f "$lock/new.img" "$lock/boot.cfg" "$lock/current.cfg"; rmdir "$lock"' EXIT
trap 'exit 1' HUP INT TERM
if [ ! -f "$disk" ]; then
    cp "$seed" "$lock/new.img"
    mv "$lock/new.img" "$disk"
fi
if [ "$mode" = gui ]; then
    printf 'SESSION=/BIN/GUI\nUSER=USER\nTHEME=FRIENDLY\n' >"$lock/boot.cfg"
else
    printf 'SESSION=/BIN/LOGO\n' >"$lock/boot.cfg"
fi
build/cons32-disk "$disk" get /SYS/BOOT.CFG "$lock/current.cfg"
if ! cmp -s "$lock/current.cfg" "$lock/boot.cfg"; then
    cp "$disk" "$lock/new.img"
    build/cons32-disk "$lock/new.img" write "$lock/boot.cfg" /SYS/BOOT.CFG
    mv "$lock/new.img" "$disk"
fi
echo "Logo personal disk: $disk"
if [ "${3:-}" != "--prepare" ]; then
    build/cons32-desktop --graphics "$version" --disk "$disk" build/kernel.c32n
fi

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
