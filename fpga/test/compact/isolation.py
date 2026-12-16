# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Check bus sources on the elaborated compact board, independent of port sizes."""
from collections import defaultdict
from copy import deepcopy
from pathlib import Path
import sys
from xml.etree import ElementTree


def refs(node):
    return {ref.attrib["name"] for ref in node.iter("varref")}


def check(label, found, expected):
    if found != expected:
        raise ValueError(f"{label}: unexpected {sorted(found - expected)}, missing {sorted(expected - found)}")


class Wiring:
    def __init__(self, module):
        self.comb = defaultdict(set)
        self.regs = defaultdict(set)
        self.outputs = {}
        self.inputs = defaultdict(list)
        for instance in module.iter("instance"):
            for pin in instance.findall("port"):
                name = instance.attrib["name"] + "." + pin.attrib["name"]
                if pin.get("direction") == "out":
                    for wire in refs(pin):
                        self.outputs[wire] = name
                elif pin.get("direction") == "in":
                    self.inputs[name].append(refs(pin))
        for item in module.findall("contassign") + module.findall("always"):
            self.trace(item, set())

    def trace(self, node, guards):
        if node.tag in ("contassign", "assign", "assigndly"):
            table = self.regs if node.tag == "assigndly" else self.comb
            for dest in refs(node[1]):
                table[dest].update(guards | refs(node[0]))
        elif node.tag == "if":
            for branch in node[1:]:
                self.trace(branch, guards | refs(node[0]))
        elif node.tag in ("always", "begin"):
            for child in node:
                if child.tag != "sentree":
                    self.trace(child, guards)
        else:
            raise ValueError(f"unreviewed wiring statement {node.tag}")

    def sources(self, nets):
        pending = set(nets)
        result = set()
        seen = set()
        while pending:
            wire = pending.pop()
            if wire in seen:
                continue
            seen.add(wire)
            if wire in self.outputs:
                result.add(self.outputs[wire])
            elif wire in self.regs:
                result.add("@" + wire)
            elif wire in self.comb:
                pending.update(self.comb[wire])
            else:
                result.add(wire)
        return result

    def port(self, endpoint, spec, copies=1):
        pins = {k.split(".")[1] for k in self.inputs if k.startswith(endpoint + ".")}
        check(endpoint, pins, set(spec))
        for pin, signals in spec.items():
            label = endpoint + "." + pin
            if len(self.inputs[label]) != copies:
                raise ValueError(f"{label}: expected {copies} instances")
            for index, wires in enumerate(self.inputs[label]):
                check(f"{label}[{index}]", self.sources(wires), set(signals.split()))

    def register(self, name, signals):
        check(name, self.sources(self.regs[name]), set(signals.split()))


def straight(names):
    return {name: name for name in names.split()}


def execution_ports(cpu):
    # Cross-check the actual nets as well as the module signature in compact-ports.md.
    allowed = {
        "alu": dict(**straight("op l m"), position="pos", width_minus_one="width_m1",
                    value="ordinary", flags="ordinary_flags"),
        "mult": dict(**straight("clk l m product"), clear="reset load_mir retire", start="mul_start",
                     valid="product_valid"),
        "operands": dict(**straight("clk reset retire read_need indexed depth destination tos nos deep_value live"),
                         operation="mir", value="writeback", fault="reg_fault")
    }
    for name, ports in allowed.items():
        instance, = (i for i in cpu.iter("instance") if i.get("name") == name)
        pins = {p.get("name"): refs(p) for p in instance.findall("port")}
        check(name, set(pins), set(ports))
        for pin, wires in ports.items():
            check(f"{name}.{pin}", pins[pin], set(wires.split()))
    bus, = (i for i in cpu.iter("instance") if i.get("name") == "bus_unit")
    for pin in bus.findall("port"):
        if any(token in pin.get("name") for token in ("stack", "fill", "spill")):
            raise ValueError("private operand file must not have a bus master")


def csc_arbitration(csc):
    # Continuation priority is captured on a hit. A live list request
    # must not propagate through CPU grant into MEM or boot completion.
    gates = ElementTree.Element("module")
    for item in csc.findall("contassign"):
        gates.append(item)
    logic = Wiring(gates)
    registered = set()
    for assignment in csc.iter("assigndly"):
        registered.update(refs(assignment[1]))
    if "offer_next" not in registered:
        raise ValueError("CSC continuation credit must be registered")
    check("CSC grant", logic.sources(["cpu_grant"]),
          {"state", "offer_next", "cold", "guest_reset", "sup_quiesce", "sweep"})
    for name in ("mem_req", "mem_write", "mem_addr", "mem_lanes", "mem_wdata", "boot_done", "boot_fault"):
        sources = logic.sources([name])
        check("CSC " + name + " list bypass", sources & {"list_cmd", "list_addr", "list_data"}, set())


def machine(modules, types):
    import csv
    from ports import width

    module = modules["cons32_machine"]
    board = Wiring(module)
    names = dict(CPU="soc", CSC="csc", GFX="gfx", SND="sound", SYS="devices", DISK="storage")
    slots = ("GFX", "SND", "DISK", "SYS")
    instances = {i.get("name"): i for i in module.iter("instance")}
    seq = list(i for i in modules["cons32_csc"].iter("instance") if i.get("name") == "sequencer")
    if len(seq) != 2:
        raise ValueError("expected two internal list engines")
    contract = Path(__file__).resolve().parents[2] / "mister/csc-ports.csv"
    expected = defaultdict(set)
    with contract.open() as f:
        for row in csv.DictReader(f):
            signal, bits = row["signal"], int(row["width"])
            for end, direction in (("source", "output"), ("sink", "input")):
                for key in slots if row[end] == "ALL_SLOTS" else (row[end],):
                    if key.startswith("SEQ"):
                        inst = seq[int(key[-1])]
                        pin = signal[5:]
                    elif key == "CSC" and row["link"].startswith("SEQ"):
                        continue
                    elif key in names:
                        inst = instances[names[key]]
                        pin = signal
                        expected[key].add(pin)
                        port = inst.find(f"port[@name='{pin}']")
                        check(f"{key}.{pin}", refs(port), {signal})
                    else:
                        continue  # Physical RAM pin translation and loader are checked below.
                    target = types[inst.get("defName")]
                    decl = target.find(f"var[@name='{pin}']")
                    if decl is None or decl.get("dir") != direction or width(types, decl.get("dtype_id")) != bits:
                        raise ValueError(f"contract violation {key}.{pin} {direction} {bits}")

    extra = dict(CSC="clk_c cold guest_reset", CPU="clk_c guest_reset boot_hold phase control_we dispatch_we "
                 "program_addr program_data program_accepted", GFX="clk_c clk_g cold guest_reset ddram_fwd "
                 "ddram_rev scaler_fwd scaler_rev", SND="clk_c clk_g clk_m guest_reset left right",
                 DISK="clk_c guest_reset mount readonly_image ack buffer_wr image_bytes buffer_addr buffer_data "
                 "buffer_q sd_lba sd_rd sd_wr", SYS="clk_c guest_reset video_clk push event_word text_selected hs vs de rgb")
    for key, instance in names.items():
        ports = {p.get("name") for p in instances[instance].findall("port")}
        check(key, ports, expected[key] | set(extra[key].split()))
    stop = ("warm @warm_pending native_dl rom_dl download native_file.hold_cpu rom_file.hold_cpu "
            "loader.loaded ram.initialized @boot_error")
    reset = "cold csc.sup_quiesced " + stop
    for key, instance in names.items():
        check(instance + " reset", board.sources(board.inputs[instance + ".guest_reset"][0]), set(reset.split()))
    board.port("ram", dict(cpu_clk="cpu_clk", clk_mem="clk_mem", power_reset="cold",
               cpu_reset=reset + " native_file.request rom_file.request", host_hold="", rom_upload="csc.mem_rom_upload",
               external_age="", age="@age", command="csc.mem_req csc.mem_write", address="csc.mem_addr",
               wdata="csc.mem_wdata", lanes="csc.mem_lanes", aux_valid="sound.pcm_valid",
               aux_write="sound.pcm_write", aux_word="sound.pcm_word", aux_data="sound.pcm_wdata"))
    board.register("mode_sync", reset + " @mode_sync devices.text_selected")
    board.register("blank_sync", reset + " @blank_sync scaler_rev")
    board.register("text_active", reset + " @blank_sync @mode_sync")
    board.register("allow_file", "cold csc.sup_quiesced ram.initialized")
    board.register("loader_reset", "cold @loader_reset")
    for reg in ("cpu_rdata", "cpu_fault", "cpu_reason", "mmio_addr", "mmio_write", "mmio_lanes", "mmio_wdata", "select"):
        writes = [n.tag for n in modules["cons32_csc"].iter() if n.tag in ("assign", "assigndly", "contassign") and reg in refs(n[1])]
        if set(writes) != {"assigndly"}:
            raise ValueError(f"unregistered bus field {reg}: {writes}")


def scratch_writes(module):
    # Verilator lowers packed local_fwd fields to bit selects. Only its
    # control bits above the 64-bit PP payload can arbitrate TRAM writes.
    scratch = deepcopy(module)
    for sel in scratch.iter("sel"):
        bus, offset = sel[0], sel[1]
        if bus.tag == "varref" and bus.get("name") == "local_fwd" and offset.tag == "const":
            if int(offset.get("name").split("'h")[1], 16) >= 64:
                bus.set("name", "local_fwd.control")
    logic = Wiring(scratch)
    for name in ("wr_mask", "wr_row", "wr_data"):
        pin = "input_store." + name
        wires, = logic.inputs[pin]
        check(pin + " PP payload bypass", logic.sources(wires) & {"local_fwd"}, set())


def graphics(modules):
    scratch_writes(modules["vr_scratch"])
    # Check the production registers, including vector fields lowered into
    # separate XML assignments. Port widths alone cannot detect a bypass.
    boundaries = {
        "vr_control": {"beat", "dispatch_fwd"},
        "vr_cp": {"issue_fwd"},
        "vr_scratch": {"read_input", "read_map", "input_addresses", "map_addresses"},
    }
    for name, signals in boundaries.items():
        registered = set()
        for assignment in modules[name].iter("assigndly"):
            registered.update(refs(assignment[1]) & signals)
        check(name + " registers", registered, signals)
        for kind in ("assign", "contassign"):
            for assignment in modules[name].iter(kind):
                check(name + " bypass", refs(assignment[1]) & signals, set())

    gates = ElementTree.Element("module")
    for item in modules["vr_control"].findall("contassign"):
        gates.append(item)
    logic = Wiring(gates)
    for signal in ("tick", "drop", "submit"):
        sources = logic.sources([signal])
        check(signal + " backpressure", sources & {
            "upload_rev", "picture_fwd", "editing_rev_ready", "guest_fwd", "level", "phase"
        }, set())


if __name__ == "__main__":
    net = ElementTree.parse(Path(sys.argv[1])).find("netlist")
    modules = {m.get("origName"): m for m in net.findall("module")}
    types = {i.get("id"): i for i in net.find("typetable")}
    types.update({i.get("name"): i for i in net.findall("module")})
    machine(modules, types)
    csc_arbitration(modules["cons32_csc"])
    print("PASS registered CSC priority and isolated memory service")
    execution_ports(modules["cons32_cpu"])
    print("PASS CPU ALU, MULT and register-file port wiring")
    graphics(modules)
    print("PASS device bus sources, registered graphics handoff and both DMA port contracts")
