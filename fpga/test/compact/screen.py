# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Rank possible register paths in Verilator --flatten --xml-only output.

Counts describe RTL operators. Vectors are whole nets. Packed
fields, mutually exclusive cases and synthesis optimizations can overstate
depth. Procedural blocking assignments, aliases and loops are approximate.
Use this to select paths for review, never to waive TimeQuest checks.
"""
import argparse
from collections import defaultdict
from functools import lru_cache
import re
from xml.etree import ElementTree


def refs(expr, depth=0):
    if expr.tag == "varref":
        yield expr.get("name"), depth
        return
    wiring = expr.tag in ("concat", "extend", "extends", "replicate", "not")
    if expr.tag in ("sel", "arraysel"):
        wiring = expr[1].tag == "const"
    for child in expr:
        yield from refs(child, depth + int(not wiring))


def graph(scope):
    edges = defaultdict(dict)
    registers = defaultdict(dict)

    def visit(node, controls=()):
        if node.tag in ("contassign", "assign", "assigndly"):
            dest = node[1]
            deps = list(refs(node[0], int(bool(controls))))
            while dest.tag in ("sel", "arraysel"):
                deps.extend(refs(dest[1], 1))
                dest = dest[0]
            if dest.tag != "varref":
                return
            table = registers if node.tag == "assigndly" else edges
            incoming = table[dest.get("name")]
            for name, weight in [*deps, *controls]:
                incoming[name] = max(weight, incoming.get(name, 0))
        elif node.tag in ("if", "case"):
            extra = tuple(refs(node[0], 1))
            for branch in node[1:]:
                visit(branch, controls + extra)
        elif node.tag in ("scope", "always", "begin", "caseitem", "while"):
            for child in node:
                visit(child, controls)

    visit(scope)
    return edges, registers


def rank(edges, registers, match):
    active = set()

    @lru_cache(None)
    def walk(net):
        if net in registers:
            return (0, (net,)) if match.search(net) else (-1, ())
        if net not in edges:
            return -1, ()
        active.add(net)
        result = longest(edges[net])
        active.remove(net)
        return result

    def longest(sources):
        best = -1, ()
        for name, weight in sources.items():
            if name in active:
                continue
            depth, chain = walk(name)
            if depth >= 0 and depth + weight > best[0]:
                if chain[-1] != name:
                    chain += (name,)
                best = depth + weight, chain
        return best

    for dest, incoming in registers.items():
        depth, chain = longest(incoming)
        if depth >= 0:
            yield depth, chain + (dest,)


def check_issue_port(edges, registers):
    # Check the flattened graphics top, so hidden paths through submodules
    # also count. Never allow a missing launch or capture to pass silently.
    origin = re.compile(r"^v2_review[.]issue_fwd$")
    if not any(origin.search(name) for name in registers):
        raise SystemExit("Missing CP issue register")
    if "v2_review.u_pp.engine.indexed_data" not in registers:
        raise SystemExit("Missing PP indexed output")
    targets = {path[-1] for _, path in rank(edges, registers, origin) if path[-1].startswith("v2_review.u_pp.")}
    allowed = {"v2_review.u_pp." + name for name in ("packet", "schedule", "rx.spare", "rx.spare_decode")}
    if targets != allowed:
        raise SystemExit(f"PP port failed, extra {len(targets - allowed)}, missing {sorted(allowed - targets)}")
    engine = re.compile(r"^v2_review[.]u_pp[.]engine[.]")
    if not any(name.startswith("v2_review.u_cp.") for name in registers):
        raise SystemExit("Missing CP registers")
    for _, path in rank(edges, registers, engine):
        if origin.search(path[-1]) or path[-1].startswith("v2_review.u_cp."):
            raise SystemExit("PP to CP bypass: " + " -> ".join(path))
    print("PASS registered PP issue and return boundaries")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("xml")
    parser.add_argument("--source", default=".")
    parser.add_argument("--target", default=".")
    parser.add_argument("--limit", type=int, default=5)
    parser.add_argument("--graphics", action="store_true",
                        help="Check routes observed in builds 63 to 65")
    parser.add_argument("--check-pp-port", action="store_true", help="Require the PP receive boundary")
    args = parser.parse_args()
    if args.limit < 1:
        parser.error("--limit must be positive")
    scope = ElementTree.parse(args.xml).find(".//scope")
    if scope is None or len(scope.findall("varscope")) < 2:
        parser.error("expected flattened Verilator XML")
    edges, registers = graph(scope)
    if args.check_pp_port:
        return check_issue_port(edges, registers)
    queries = [(args.source, args.target)]
    if args.graphics:
        queries = [
            ("u_pp[.]bases$", "u_scratch[.]input_store.*bytes$"),
            ("u_pp[.]req_slot$", "u_scratch[.]input_store.*bytes$"),
            ("u_control[.]length$", "u_drain[.]position$"),
            ("u_control[.]dest$", "u_control[.]upload_pages$"),
            ("u_blitter[.]last_lane$", "u_control[.]"),
        ]
    for source, target in queries:
        start, end = re.compile(source), re.compile(target)
        if not any(start.search(net) for net in registers):
            print(f"{source} -> {target} (no matching source register)")
            continue
        if not any(end.search(net) for net in registers):
            print(f"{source} -> {target} (no matching destination register)")
            continue
        paths = rank(edges, registers, start)
        rows = [(n, path) for n, path in paths if end.search(path[-1])]
        print(f"{source} -> {target}: {len(rows)} candidate destinations")
        for n, path in sorted(rows, reverse=True)[:args.limit]:
            print(f"  {n} RTL operations", " -> ".join(
                net.removeprefix("cons32_machine.").removeprefix("video.graphics.")
                for net in path if "__VdfgTmp" not in net and "__Vfunc_" not in net))


if __name__ == "__main__":
    main()
