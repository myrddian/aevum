# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Print the compact production port contract from Verilator's elaborated XML."""
import sys
from collections import defaultdict
from xml.etree import ElementTree


def width(types, key):
    node = types[key]
    if node.tag == "basicdtype":
        return abs(int(node.get("left", 0)) - int(node.get("right", 0))) + 1
    if node.tag == "structdtype":
        return sum(width(types, field.attrib["sub_dtype_id"]) for field in node)
    if node.tag in ("refdtype", "enumdtype"):
        return width(types, node.attrib["sub_dtype_id"])
    raise ValueError(f"Unsupported port type {node.tag} {key}")


def extract(netlist, top):
    types = {entry.attrib["id"]: entry for entry in netlist.find("typetable")}
    contracts = defaultdict(set)
    for module in netlist.findall("module"):
        ports = []
        for port in module.findall("var[@dir]"):
            name = port.attrib["origName"]
            bits = width(types, port.attrib["dtype_id"])
            ports.append((port.attrib["dir"], name, bits))
        contracts[module.attrib["origName"]].add(tuple(sorted(ports)))
    if top not in contracts:
        raise ValueError(f"Expected {top}")
    return contracts


def report(contracts):
    print("""<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact board port contract

The table covers the hierarchy rooted at `cons32_machine` and the wrapper's
[board synchronizers](../../docs/adr/0056-mister-wrapper.md).
Each row counts all bits in one direction, including clocks, resets and
packed fields. Bidirectional pins appear once. Repeated instances with
identical ports share a row. The counts describe module boundaries and
cannot be added to obtain a package pin count. See [the CSC link contract](csc-io.md) and [CPU ports](cpu-ports-68.md)
for ownership and transfer timing. The [bus test](../test/compact/bus.sh)
compares these names, directions and widths with the elaborated design.

| Module | Direction | Bits | Ports and widths |
|---|---|---:|---|""")
    for name, variants in sorted(contracts.items()):
        for ports in sorted(variants):
            for direction in ("input", "output", "inout"):
                fields = [(p, w) for d, p, w in ports if d == direction]
                if fields:
                    total = sum(w for p, w in fields)
                    names = ", ".join(f"`{p}[{w}]`" for p, w in fields)
                    print(f"| `{name}` | {direction} | {total} | {names} |")


if __name__ == "__main__":
    machine = extract(ElementTree.parse(sys.argv[1]).find("netlist"), "cons32_machine")
    sync = extract(ElementTree.parse(sys.argv[2]).find("netlist"), "cons32_board_sync")
    machine.update(sync)
    report(machine)
