# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
"""Validate logical cuts against the standalone execution contract."""
from pathlib import Path
import sys
from xml.etree import ElementTree

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "compact"))
from ports import extract

arithmetic = "clk clear start tag:2 x:32 y:32"
result = "done result_tag:2 value:32"
expected = {
    "cons32_split_exec": ("clk reset flush live:7 tos:32 nos:32 in_valid op:5 lhs:6 rhs:6 dst:6 imm:32 out_ready",
                          "in_ready out_valid out_dst:6 out_value:32 out_flags:3 out_fault:4 empty"),
    "cons32_split_mul": (arithmetic + " mode:2", result),
    "cons32_radix4": (arithmetic + " signed_mode modulo", result + " busy"),
    "cons32_alu": ("op:4 l:32 m:32 position:5 width_minus_one:5", "value:32 flags:3"),
    "cons32_predict": ("clk reset pc:32 opcode:8 wide target:32 resolve resolved_pc:32 "
                       "resolved_opcode:8 resolved_wide taken clear_stack", "next_pc:32"),
}
actual = {}
for path, name in zip(sys.argv[1:], ("cons32_split_exec", "cons32_predict")):
    actual.update(extract(ElementTree.parse(path).getroot().find("netlist"), name))
for name, groups in expected.items():
    ports = []
    totals = []
    for direction, group in zip(("input", "output"), groups):
        total = 0
        for token in group.split():
            pin, _, width = token.partition(":")
            total += int(width or 1)
            ports.append((direction, pin, int(width or 1)))
        totals.append(total)
    if actual.get(name) != {tuple(sorted(ports))}:
        raise ValueError(f"{name} differs from the contract: {actual.get(name)}")
    print(f"PASS {name} inputs {totals[0]} outputs {totals[1]}")
