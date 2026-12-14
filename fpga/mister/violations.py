# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Group failing TimeQuest endpoints by source so related fixes can share one fit."""
import csv
import re
import sys
from collections import defaultdict
from pathlib import Path

CHECKS = ("setup", "hold", "recovery", "removal")


def source(name):
    # Collapse vector bit numbers and fitter replicas of the same leaf only.
    parent, sep, leaf = name.rpartition("|")
    leaf = re.sub(r"~(?:_?duplicate).*", "", leaf, flags=re.IGNORECASE)
    return parent + sep + re.sub(r"\[\d+\]", "", leaf)


def worst(rows):
    return min(rows, key=lambda row: float(row["slack_ns"]))


def endpoints(rows):
    unique = {}
    for row in rows:
        if row["check"] not in CHECKS or not row["to"] or float(row["slack_ns"]) > 0:
            raise ValueError(f"Unexpected violation: {row}")
        key = row["check"], row["to"]
        unique[key] = worst((row, unique[key])) if key in unique else row
    return list(unique.values())


def group(rows, field):
    result = defaultdict(list)
    for row in rows:
        result[field(row)].append(row)
    return sorted(result.items(), key=lambda item: (-len(item[1]), float(worst(item[1])["slack_ns"])))


def report(folder):
    with (folder / "violations.tsv").open(encoding="utf-8", newline="") as file:
        rows = endpoints(csv.DictReader(file, delimiter="\t"))
    with (folder / "violation-groups.tsv").open("w", encoding="utf-8", newline="") as file:
        writer = csv.writer(file, delimiter="\t", lineterminator="\n")
        writer.writerow(("check", "source_group", "endpoints", "worst_ns", "levels", "data_ns",
                         "corner", "launch", "latch", "from", "to"))
        for check in CHECKS:
            paths = [row for row in rows if row["check"] == check]
            groups = group(paths, lambda row: source(row["from"]))
            summary = f"{check}: {len(paths)} failing endpoints in {len(groups)} source groups"
            if paths:
                summary += f", worst {worst(paths)['slack_ns']} ns"
            print(summary)
            for name, entries in groups:
                path = worst(entries)
                writer.writerow((check, name, len(entries), path["slack_ns"], path["levels"],
                                 path["data_ns"], path["corner"], path["launch"], path["latch"],
                                 path["from"], path["to"]))


if __name__ == "__main__":
    report(Path(sys.argv[1]) / "output_files")
