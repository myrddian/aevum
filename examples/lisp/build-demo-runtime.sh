#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

set -eu

if [ "$#" -ne 2 ]; then
    printf 'Usage: sh build-demo-runtime.sh maze|robo|robo2|factory OUTPUT\n' >&2
    exit 2
fi

flavor=$1
graphics=gfx
library=build/compat/libgfx.o
if [ "$flavor" = robo2 ]; then
    flavor=robo
    graphics=g2
    library=build/libg2.o
fi
output=$2
demo=examples/lisp
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
trap 'exit 1' INT TERM
if [ "${OS:-}" != Windows_NT ]; then
    trap 'exit 1' HUP
fi

python3 - "$flavor" "$scratch/primitives.c" <<'PY'
from pathlib import Path
import sys

builtins = {
    "factory": [("%RM-MAP", "rm_map"), ("%RM-FRAME", "rm_frame"),
                ("%RM-INPUT", "rm_input"), ("%RM-CLOSE", "rm_close")],
    "maze": [("%MAZE-VIEW", "maze_view"), ("%MAZE-KEY", "maze_key"), ("%MAZE-PLAY", "maze_play")],
    "robo": [("%SOCCER-EVAL", "robo_soccer_eval"), ("%SOCCER-REPLAY", "robo_soccer_replay"),
             ("%SOCCER-SCREEN", "robo_soccer_screen")],
}[sys.argv[1]]
source = Path("system/lisp/primitives.c").read_text()
anchor = "static const BuiltinEntry builtins[] = {\n"
if source.count(anchor) != 1:
    raise SystemExit("Cannot locate the Lisp primitive table")
declarations = "".join(f"LispValue {name}(LispWorld *, const char *, LispValue);\n"
                       for _, name in builtins)
entries = "".join(f'    {{"{key}", {name}}},\n' for key, name in builtins)
Path(sys.argv[2]).write_text(source.replace(anchor, declarations + anchor + entries))
PY

{
    printf '%s\n' '#define LISP_APPLICATION 1'
    cat system/lisp/repl.c
} > "$scratch/repl.c"

case "$flavor" in
    factory)
        python3 "$demo/robo-maze/art.py" > "$scratch/factory-art.h"
        set -- compiler/runtime/print.c "$demo"/robo-maze/*.c "$demo"/robo-maze/audio/*.c
        cp "$demo/robo-maze/lisp_device_config.h" "$scratch/lisp_device_config.h"
        ;;
    maze)
        set -- "$demo/maze-launch.c" "$demo/maze-3d-input.c" "$demo/maze-cute-play.c" \
               "$demo/maze-cute-scene.c" "$demo/maze-view.c" examples/graphics/guest/stage.c
        ;;
    robo)
        python3 "$demo/robo-soccer/pitch-art.py" > "$scratch/pitch-art.h"
        python3 "$demo/robo-soccer/music-score.py" > "$scratch/music-score.h"
        if [ "$graphics" = g2 ]; then
            set -- "$demo/robo-soccer/v2/display.c"
            for source in "$demo"/robo-soccer/*.c; do
                case "$source" in
                    */display.c|*/pitch.c) ;;
                    *) set -- "$@" "$source" ;;
                esac
            done
        else
            set -- "$demo"/robo-soccer/*.c
        fi
        ;;
esac
if [ "$flavor" = factory ]; then
    {
        printf '%s\n' '#include "robo-maze/slots.h"' '#define BAND_FIRST rm_slot_band(0)' \
            '#define BAND_SECOND rm_slot_band(1)'
        cat system/lisp/band_storage.c
    } > "$scratch/band_storage.c"
fi
for source in system/lisp/*.c; do
    case "$source" in
        */primitives.c) set -- "$@" "$scratch/primitives.c" ;;
        */repl.c)
            if [ "$flavor" != factory ]; then
                set -- "$@" "$scratch/repl.c"
            fi
            ;;
        */band_storage.c)
            if [ "$flavor" = factory ]; then
                set -- "$@" "$scratch/band_storage.c"
            else
                set -- "$@" "$source"
            fi
            ;;
        *) set -- "$@" "$source" ;;
    esac
done
# ROBO2 drives graphics through its own primitives. Use the embedded Lisp
# configuration without DEVICE-CALL so the binary links only LIBG2.
set -- "$@" "$demo/demo-start.c"
if [ "$graphics" = g2 ]; then
    includes="$demo/robo-soccer"
else
    includes=system/lisp/device
    set -- "$@" system/lisp/device/*.c system/lisp/device/*.HC
fi
build/aevumcc --compile-all -c -I kernel/include -I "$scratch" -I "$includes" -I system/lisp \
    -I "$demo" -o "$scratch/runtime.o" "$@"
set -- "$scratch/runtime.o" "$library" build/libsnd.o
if [ "$flavor" = maze ]; then
    set -- "$@" build/libdraw.o build/libtext.o build/libscene2.o build/libpp.o \
           build/libgfxcore.o build/libg2-driver.o
fi
build/aevum-ld --libc build/libc.o -o "$output" "$@"

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
