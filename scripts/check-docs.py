#!/usr/bin/env python3
# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""Fail on broken Markdown links, local machine paths and documents in retired folders.

Usage: python3 scripts/check-docs.py [ROOT]
"""

import os
import re
import subprocess
import sys

LINK = re.compile(r"\]\(([^)\s#]*)(?:#([^)\s]+))?\)")
SCHEME = re.compile(r"[a-z][a-z0-9+.-]*:")
# Built from parts so that this file does not match itself.
LOCAL = re.compile("/" + r"Users/\w|/private" + r"/tmp\b|[A-Z]:\\" + r"Users\\\w")
# These moved to archive/. docs/ describes only the current system.
RETIRED = ("docs/adr/", "docs/research/", "docs/superpowers/")


def tracked():
    run = subprocess.run(["git", "ls-files", "-z"], capture_output=True, check=False)
    if run.returncode != 0:
        return None
    return [name for name in run.stdout.decode().split("\0") if os.path.isfile(name)]


def read(path):
    try:
        with open(path, encoding="utf-8") as file:
            return file.read()
    except UnicodeDecodeError:
        return None


def prose(text):
    """The lines outside code fences, with their numbers."""
    fence = False
    for number, line in enumerate(text.split("\n"), 1):
        if line.lstrip().startswith("```"):
            fence = not fence
        elif not fence:
            yield number, line


def anchors(text):
    """The anchors GitHub gives a document's headings, and its explicit ids."""
    seen = {}
    names = set(re.findall(r'(?:id|name)="([^"]+)"', text))
    for _, line in prose(text):
        heading = re.match(r"#+ (.*)", line)
        if not heading:
            continue
        title = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", heading[1]).strip().lower()
        slug = re.sub(r"[^\w\- ]", "", title).replace(" ", "-")
        count = seen.get(slug, 0)
        seen[slug] = count + 1
        names.add(f"{slug}-{count}" if count else slug)
    return names


def check_links(path, text, known):
    for number, line in prose(text):
        for target, anchor in LINK.findall(re.sub(r"`[^`]*`", "", line)):
            if SCHEME.match(target):
                continue
            full = os.path.normpath(os.path.join(os.path.dirname(path), target)) if target else path
            if not os.path.exists(full):
                yield f"{path}:{number}: broken link {target}"
            elif anchor and full.endswith(".md"):
                if full not in known:
                    known[full] = anchors(read(full) or "")
                if anchor not in known[full]:
                    yield f"{path}:{number}: no heading #{anchor} in {full}"


def main():
    os.chdir(sys.argv[1] if len(sys.argv) > 1 else ".")
    files = tracked()
    if files is None:
        print("check-docs: skipped, not a git checkout")
        return 0
    errors = []
    known = {}
    for path in files:
        if path.startswith(RETIRED):
            errors.append(f"{path}: belongs in archive/, see AGENTS.md")
        text = read(path)
        if text is None:
            continue
        for number, line in enumerate(text.split("\n"), 1):
            if LOCAL.search(line):
                errors.append(f"{path}:{number}: local machine path")
        if path.endswith(".md"):
            errors.extend(check_links(path, text, known))
    for error in errors:
        print(f"error: {error}")
    print(f"check-docs: {len(errors)} error(s)")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
