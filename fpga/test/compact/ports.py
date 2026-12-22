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


def check_expansion(machine, expanded):
    widened = {
        ("cons32_cache_bank", "data"),
        ("cons32_cache_bank", "q"),
        ("cons32_dcache", "victim_tag"),
        ("cons32_data_path", "probe_tag"),
        ("cons32_cpu", "probe_tag"),
        ("cons32_csc_cpu", "cpu_probe_tag"),
        ("cons32_csc", "cpu_probe_tag"),
    }
    found = set()
    for module, variants in machine.items():
        expected = set()
        for ports in variants:
            profile = []
            for direction, name, bits in ports:
                if module == "cons32_cache_bank" and name in ("data", "q") and bits in (8, 20):
                    profile.append((direction, name, bits))
                    continue
                if (module, name) in widened:
                    found.add((module, name))
                    if module == "cons32_cache_bank":
                        assert bits in (44, 45)
                    else:
                        assert bits == 13
                    bits += 1
                profile.append((direction, name, bits))
            expected.add(tuple(profile))
        if expanded.get(module) != expected:
            raise ValueError(f"Unexpected 32 MiB port change in {module}")
    if expanded.keys() != machine.keys() or found != widened:
        raise ValueError("Incomplete 32 MiB port comparison")


def report(contracts):
    print("""<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact board port contract

The table covers the hierarchy rooted at `cons32_machine` and the wrapper's
[board synchronizers](../../archive/adr/0056-mister-wrapper.md).
Each row counts all bits in one direction, including clocks, resets and
packed fields. Bidirectional pins appear once. Repeated instances with
identical ports share a row. The counts describe module boundaries and
cannot be added to obtain a package pin count. See [the CSC link contract](csc-io.md), [CPU ports](cpu-ports-68.md) and [split execution](../processor/split/integration.md)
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
    if len(sys.argv) == 4:
        expanded = extract(ElementTree.parse(sys.argv[3]).find("netlist"), "cons32_machine")
        check_expansion(machine, expanded)
        machine = expanded
    machine.update(sync)
    report(machine)
