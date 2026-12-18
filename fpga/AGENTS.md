<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# FPGA development

## Read before any RTL work

Before planning, generating or editing RTL, read the
[whole-machine architecture review](../archive/research/machine-review/README.md)
and inspect the relevant [block diagrams](../archive/research/machine-review/index.html).
Identify the target profile, the applicable specification and ADRs, and the owners
of the signals you will change. For Graphics V2 work, read
[Intro to V2 and Architecture](graphic/README.md) before defining ports or pipelines.
For pixel work, also read the
[PP function and prior-art guide](../archive/research/machine-review/pixel-processor.md).
Use the C model to check observable results and ordering. Derive the circuit from
the interface contract, memory ports, timing and area budget. Keep simulator-only
traces and predictive cost calculations out of the RTL.

**CPU address pins are always 32 bits, A[31:0].** Preserve the full guest byte
address through the CPU and SoC ports, CPU/DMA arbitration, request latches,
waits, retries, decode, snooping and fault reporting. Never size these paths
from installed RAM. `RAM_BITS = 24` describes a 16 MiB RAM region. Only after
full address decode may a selected endpoint derive a narrower local index.

For bus changes, check the elaborated address port widths and run the
[address alias check](../archive/research/machine-review/README.md#cpu-address-lines).
On the 16 MiB machine, `0x0005A004` selects RAM, `0xF005A004` selects IRQ ENABLE
and `0x0105A004` must fault. All three have identical low 24 bits.

Follow the [project coding standard](../docs/coding-standard.md) for all project-owned
RTL, simulation drivers and test programs.

## Define the hardware interface before writing RTL

- Keep devices independent. Use the defined buses for all inter-device
  transactions. MMIO is part of the CPU address space. A CPU or DMA
  access presents the same address, command, data and lanes. Keep the
  grant, list identity and execution state inside the bus master and
  arbiter. Never add a private device link or use device readiness to
  reset or pause unrelated devices.
- For the compact board, run `sh fpga/test/compact/bus.sh` to check
  actual signal sources as well as port widths. Investigate a failed
  isolation check at the offending connection. See
  [ADR 0053](../archive/adr/0053-compact-isolation.md).
- For each new or changed production block boundary, write its interface contract first.
  Name the state the block owns, its caller, and the operations that may cross the boundary.
  List the ports by direction and width, their source and consumer, and when each value is valid.
  Specify the clock, reset, request acceptance, completion, stalls and fault behavior.
- Trace a representative operation through each boundary. Identify the payload and handshake
  each neighbour needs on each edge, which state stays with its owner, and which wires are
  private to the combined subsystem. Account for both sides of any wrapper in the port total.
- Give each interface a bit budget from its declared ports. Count every packed field, bus bit
  and sideband, including members of SystemVerilog interfaces and structs. Compare changes by
  boundary. Record internal wires, standalone virtual pins and board pins separately.
- A port addition, widening, or change of meaning is a contract change. Update the contract
  with the consuming operation and its timing requirement before changing the port list.
  Keep one owner for each register. Production blocks communicate through declared ports;
  hierarchical access to another block's state and test-only probes belong in verification.
- Use the existing 32-bit address/data transaction for guest-visible control and status.
  A client of an endpoint depends on the endpoint's transaction response. A new sideband
  needs a named consumer that acts on it on a specified edge. A model field or a value
  available in a neighbouring block is insufficient reason to import it.
- Check the elaborated port names, directions and widths against the contract in the block's
  regression. Exercise the handshake and observable effects at the specified edges.
  The [one-list COPY contract](../archive/adr/0043-copy-only-fpga.md#rtl-interfaces) is a worked example.

## Source layout and notices

- Keep synthesizable processor logic in `fpga/processor/`. Put FPGA verification
  applications, C and C++ adapters, testbenches and their runners under `fpga/test/`.
  Link the existing C reference model from `hardware/`.
- Add the project copyright and `SPDX-License-Identifier: GPL-3.0-or-later` to each
  project-owned FPGA source and test file. Preserve upstream notices and record the
  origin of imported files in the [provenance record](../docs/provenance/sources.md).
- In a MiSTer core project, keep the framework's `sys/` at its upstream revision.
  Instantiate core RTL from the top-level `emu` wrapper. List core sources in
  `files.qip`, keep `.qsf` edits minimal, and put core timing constraints in `.sdc`.
  Upstream targets Quartus 17.0.x and recommends 17.0.2.
  [MiSTer core template](https://github.com/MiSTer-devel/Template_MiSTer#source-structure)

## HDL style and size

- Indent HDL with tabs. Align related ports, assignments and block endings. Use
  `_n` for active-low signals. Document the sampling edge, reset behavior and any
  latency that matters to the caller.
  [MiSTer HDL guidelines](https://mister-devel.github.io/MkDocs_MiSTer/developer/principles/)
- Give each source file one responsibility. The project warning and hard limits
  are 400 and 450 lines per file, and 60 and 100 lines per routine. Apply the
  routine limits to HDL functions, tasks and procedural blocks as well as test
  functions. Split at a hardware or test responsibility boundary. Keep one
  logical operation per line.

## Keep the production design small

- Use the simplest hardware that meets the specification and its clock contract. The CPU,
  graphics, sound and memory controllers share one Cyclone V. Account for the other blocks
  when choosing ports, RAM copies and datapaths.
- Every production interface signal needs a hardware consumer. Share existing buses for
  infrequent operations when doing so preserves execution timing. Put register dumps, trace
  buses and test-only read ports in `fpga/test/`.
- Use the shared memory transaction for CPU reads and writes of MMIO registers. Keep register
  state with its device and return the selected value on the existing 32-bit read bus. Expose
  a dedicated signal only when a hardware action requires it, such as an interrupt or a bus grant.
- For changes that materially affect resources, compare before and after using the same
  device and clock constraint. Report fitted ALMs, M10Ks, DSPs and timing slack. For interface
  changes also count physical and virtual pins. Use the C lockstep tests to check cycle behavior.
- For buffers intended for block RAM, inspect the per-entity register and memory counts after
  synthesis. Confirm that Quartus used the intended memory blocks and report their fitted count.
- Use existing MiSTer implementations of comparable CPUs or peripherals as sizing guides.
  Compare the relevant block on the same FPGA, identify the source revision and report units
  and build settings. Keep whole-machine totals separate from CPU-only figures. Architecture
  differences can justify a larger block. Record what accounts for the difference.

## Processor verification

Run `sh fpga/test/test.sh` after changes to CPU behavior. Load the same program
image into the C reference and the Verilated RTL. Drive matching reset and bus
inputs and compare settled state at every rising-edge boundary, including waits,
faults and the terminal clock. On the first mismatch, report the cycle, signal
and both values, and retain the input needed to replay it. Use the specification
to resolve disagreements. See the [differential contract](../docs/fpga-and-verification.md#differential-contract).

Report simulation results, generation of a MiSTer `.rbf`, and post-fit timing
closure separately. Include the Quartus version when reporting a build.
