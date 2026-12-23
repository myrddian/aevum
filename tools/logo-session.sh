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
disk="$home/v2.img"
lock="$disk.lock"
if ! mkdir "$lock" 2>/dev/null; then
    echo "Cannot lock $disk. Close the other Logo session first." >&2
    exit 1
fi
trap 'rm -f "$lock/file" "$lock/list" "$lock/new.img" "$lock/boot.cfg" "$lock/current.cfg"; rmdir "$lock"' EXIT
trap 'exit 1' HUP INT TERM

# Logo once kept its work in v1.img, for a display that is gone. Copy that work
# to the new disk and leave the old one as it is.
copy_old_work() {
    for folder in /WORK/LOGO /WORK/LOGO/DESK; do
        build/aevum-disk "$home/v1.img" ls "$folder" >"$lock/list" 2>/dev/null || return 0
        build/aevum-disk "$lock/new.img" mkdir "$folder"
        cut -f1 "$lock/list" | while IFS= read -r name; do
            case "$name" in
                */) continue ;;
            esac
            build/aevum-disk "$home/v1.img" get "$folder/$name" "$lock/file"
            build/aevum-disk "$lock/new.img" write "$lock/file" "$folder/$name"
        done
    done
}

if [ ! -f "$disk" ]; then
    cp build/system-v2.img "$lock/new.img"
    if [ -f "$home/v1.img" ]; then
        copy_old_work
    fi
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
