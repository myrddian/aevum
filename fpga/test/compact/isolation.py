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


def machine(module):
    board = Wiring(module)
    cpu = "cpu_clk"
    programming = "native_file.hold_cpu rom_file.hold_cpu"
    reset = "ram.initialized soc.loaded warm download " + programming
    access = "soc.advance soc.command soc.address soc.lanes"
    decode = "soc.command soc.address soc.waited devices.selected video.selected @video_pending"
    shared = dict(clk=cpu, reset=reset)
    board.port("video", dict(clk="gfx_clk", cpu_clk=cpu, power_reset="cold", machine_reset=reset,
                             address="@request", command="@request", lanes="@request", wdata="@request",
                             ddram_rev="ddram_rev", scaler_rev="scaler_rev"))
    board.port("audio", dict(**shared, dsp_clk="gfx_clk", clk_mem="clk_mem", request=access, write="soc.command",
                             offset="soc.address", data="soc.wdata", aux_accept="ram.aux_accept",
                             aux_reply="ram.aux_reply", aux_q="ram.aux_q"))
    board.port("interrupts", dict(**shared, request=access, write="soc.command", regno="soc.address",
                                  data="soc.wdata", events="video.irq6 video.irq9 video.irq10 "
                                  "audio.irq devices.irq_events soc.event_irq"))
    host = straight("mount readonly_image image_bytes ack buffer_wr buffer_addr buffer_data event_word")
    board.port("devices", dict(**shared, **host, clk_mem=cpu, advance="soc.advance", cmd="soc.command",
                               address="soc.address", lanes="soc.lanes", data="soc.wdata", push="input_push"))
    board.port("boot_video", dict(cpu_clk=cpu, video_clk="video_clk", word_index="soc.address",
                                  lanes="soc.lanes", data="soc.wdata",
                                  write_text=reset + " soc.advance soc.address soc.command devices.error"))
    for loader, start in (("native_file", "native_dl"), ("rom_file", "rom_dl")):
        ready = "ram.ready rom_file.request" if loader == "native_file" else "ram.ready"
        board.port(loader, dict(clk=cpu, download=start, initialized="ram.initialized", ready=ready,
                                cold="@loader_reset", **straight("wr file_address file_data")))
    board.port("ram", dict(cpu_clk=cpu, clk_mem="clk_mem", power_reset="cold", cpu_reset=reset, host_hold="download",
                           rom_upload="rom_file.request", external_age=programming, age="soc.waited",
                           command=decode + " " + programming + " rom_file.request native_file.request",
                           address=programming + " rom_file.request rom_file.address native_file.address soc.address",
                           wdata=programming + " rom_file.request rom_file.data native_file.data soc.wdata",
                           lanes=programming + " rom_file.request rom_file.lanes native_file.lanes soc.lanes",
                           aux_valid="audio.aux_valid", aux_write="audio.aux_write",
                           aux_word="audio.aux_word", aux_data="audio.aux_data"))
    reason = decode + " soc.lanes interrupts.refused audio.refusal devices.refusal @gfx_reason"
    board.port("soc", dict(**shared, irq="interrupts.irq", boot_hold="@guest_started",
                           cold="@loader_reset", **straight("download wr file_address file_data"),
                           ready=decode + " " + reset + " soc.lanes ram.ready audio.ready",
                           bus_fault=decode + " soc.lanes ram.error devices.error audio.error @gfx_fault",
                           bus_refusal=reason, rdata=decode + " soc.lanes interrupts.refused audio.refusal "
                           "interrupts.readback audio.rdata devices.readback ram.rdata @gfx_q"))
    board.register("loader_reset", "cold @loader_reset")
    board.register("gfx_seen", reset + " video.initialized")
    board.register("guest_started", reset + " @gfx_seen")
    transaction = " soc.waited video.ready video.selected"
    board.register("request", reset + transaction + " soc.address soc.command soc.lanes soc.wdata devices.selected")
    board.register("video_pending", reset + transaction)
    board.register("gfx_q", "video.ready video.rdata")
    board.register("gfx_fault", "video.ready video.fault")
    board.register("gfx_reason", "video.ready video.reason")
    board.register("mode_sync", reset + " @mode_sync devices.text_selected")
    board.register("blank_sync", reset + " @blank_sync scaler_rev")
    board.register("text_active", reset + " @blank_sync @mode_sync")


def arbitration(modules):
    soc = Wiring(modules["cons32_dual_soc"])
    soc.port("port", dict(clk="clk", reset="reset", advance="boot_hold cpu.phase download reset",
                          terminal_edge="cpu.stopping", cpu_busy_next="cpu.next_busy", ready="ready",
                          bus_fault="bus_fault bus_refusal port.list_owner", cpu_command="cpu.bus_command",
                          cpu_waited="cpu.bus_waited", cpu_address="cpu.bus_addr", cpu_data="cpu.bus_wdata",
                          rdata="rdata", cpu_lanes="cpu.bus_lanes"))
    bus = Wiring(modules["cons32_dual_cpu_port"])
    access = "@list_owner cpu_address cpu_command cpu_lanes"
    bus.port("sequencer", dict(**straight("clk reset advance bus_fault"), complete="@list_owner @owner ready",
                               reg_read=access, reg_write=access, regno="cpu_address", reg_data="cpu_data",
                               data_in="rdata"), copies=2)
    grant = "@list_owner @turn advance cpu_busy_next cpu_command reset sequencer.command terminal_edge"
    bus.register("grant_command", grant)
    bus.register("grant_address", grant + " sequencer.address")
    bus.register("grant_data", grant + " sequencer.write_data")
    sources = dict(address="cpu_address @grant_address", wdata="cpu_data @grant_data",
                   command="cpu_command cpu_address @grant_command", waited="cpu_waited @age", lanes="cpu_lanes")
    for name, pins in sources.items():
        check(name, soc.sources([name]), {"port." + name})
        check(name, bus.sources([name]), {"@list_owner", *pins.split()})
    config = {"list_base", "desc_base", "list_count", "desc_count"}
    writes = defaultdict(set)
    for assign in modules["cons32_compact_seq"].iter("assigndly"):
        for name in refs(assign[1]) & config:
            writes[name].update(refs(assign[0]))
    for name in config:
        check(name, writes[name], {"reg_data"})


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
    machine(modules["cons32_machine"])
    arbitration(modules)
    graphics(modules)
    print("PASS device bus sources, registered graphics handoff and both DMA grants")
