# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check only the externally visible synthesis port contract."""
import sys
from xml.etree import ElementTree

xml = ElementTree.parse(sys.argv[1])
ports = {}
for pin in xml.findall(".//module[@name='cons32_synth']/var[@dir]"):
    typ = xml.find(".//typetable/basicdtype[@id='%s']" % pin.get("dtype_id"))
    width = int(typ.get("left", "0")) - int(typ.get("right", "0")) + 1
    ports[pin.get("name")] = (pin.get("dir"), width)
expect = {name: ("input",1) for name in ("clk","reset","tick","accept","writing")}
expect.update(offset=("input",12), data=("input",32), shape_word=("input",32), q=("output",32), refusal=("output",3))
for name in ("left","right","send"):
    expect[name] = ("output",22)
assert ports == expect, ports
print("PASS standalone interface 81 in, 101 out")
