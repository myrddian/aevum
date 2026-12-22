#!/bin/sh
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

# Rename CONS-32 to AEVUM across tracked files and paths.
# Usage: sh scripts/rename-aevum.sh [--dry-run]
# Run from the repository root on a clean tree. Rerunning on a renamed tree changes nothing,
# so a branch made before the sweep can run it again after rebasing.

dry=0
[ "${1:-}" = "--dry-run" ] && dry=1

if [ ! -f AGENTS.md ] || ! git rev-parse --git-dir >/dev/null 2>&1; then
    echo "rename-aevum: run from the repository root" >&2
    exit 2
fi
if [ "$dry" -eq 0 ] && [ -n "$(git status --porcelain)" ]; then
    echo "rename-aevum: the working tree is not clean" >&2
    exit 2
fi

# Files that describe the rename keep the old names.
keep=':!scripts/rename-aevum.sh :!docs/rename-aevum.md'
pattern='CONS-32|CONS32|Cons32|cons32|fantasy-os|fantasy-system'

# Markdown gets the display name. Code, guest strings and test expectations get ASCII,
# because the guest font has no Æ glyph.
# Sentences that give the old name as history keep it, and code in Markdown gets the ASCII name,
# since it quotes what the machine prints and what files are called.
prose='$fence = !$fence if /^\s*```/; if ($fence) { s/CONS-32/AEVUM/g }
    s/(`[^`]*`)/(my $code = $1) =~ s,CONS-32,AEVUM,g; $code/ge;
    s/(?<!formerly )(?<!called )CONS-32/ÆVUM/g'
ascii='s/CONS-32/AEVUM/g'
# The marker at the end of a protected kernel image is an on-disk constant of 16 bytes. A shorter
# one would leave the image an odd length.
# MiSTer cores and launchers built before the rename also keep the names they have on the card.
upper='CONS32(?!:MMU:USER1|[-_](User9367|Mem3204|Auto3204|PP64|64|Overtone|Patchbay|GravitasVR)\b)'
idents="s/$upper/AEVUM/g; s/Cons32/Aevum/g; s/cons32/aevum/g"
repo='s{myrddian/fantasy-os}{myrddian/aevum}g; s/fantasy-os/aevum/g; s/fantasy-system/aevum/g'

rename_contents()
{
    # shellcheck disable=SC2086 # $keep holds separate pathspecs.
    git grep -I -l -E "$pattern" -- . $keep | while IFS= read -r file; do
        case "$file" in
        *.md) expr="$prose; $idents; $repo" ;;
        *) expr="$ascii; $idents; $repo" ;;
        esac
        if [ "$dry" -eq 1 ]; then
            echo "edit $file"
        else
            perl -CSD -Mutf8 -pi -e "$expr" "$file" || exit 1
        fi
    done
}

renamed_path()
{
    printf '%s\n' "$1" | perl -pe 's/CONS32/AEVUM/g; s/Cons32/Aevum/g; s/cons32/aevum/g'
}

rename_paths()
{
    # Deepest paths first, so a directory moves after the files inside it.
    git ls-files | grep -E 'CONS32|Cons32|cons32' | awk '{ print length, $0 }' | sort -rn | cut -d' ' -f2- |
        while IFS= read -r path; do
            dir=$(dirname "$path")
            base=$(basename "$path")
            new_base=$(renamed_path "$base")
            [ "$base" = "$new_base" ] && continue
            if [ "$dry" -eq 1 ]; then
                echo "move $path -> $dir/$new_base"
            else
                git mv "$path" "$dir/$new_base" || exit 1
            fi
        done
    # Directory names: rename each matching directory once, deepest first.
    git ls-files | while IFS= read -r path; do dirname "$path"; done | sort -u |
        grep -E '(^|/)[^/]*(CONS32|Cons32|cons32)[^/]*$' | awk '{ print length, $0 }' | sort -rn | cut -d' ' -f2- |
        while IFS= read -r dir; do
            new_dir="$(dirname "$dir")/$(renamed_path "$(basename "$dir")")"
            if [ "$dry" -eq 1 ]; then
                echo "move $dir/ -> $new_dir/"
            else
                git mv "$dir" "$new_dir" || exit 1
            fi
        done
}

rename_contents || exit 1
rename_paths || exit 1

left=$(git grep -I -E 'CONS32|Cons32|cons32' -- . $keep 2>/dev/null |
    perl -ne "print if /$upper|Cons32|cons32/" | wc -l | tr -d ' ')
if [ "$dry" -eq 0 ] && [ "$left" -ne 0 ]; then
    echo "rename-aevum: $left lines still name cons32" >&2
    exit 1
fi
echo "rename-aevum: done"
