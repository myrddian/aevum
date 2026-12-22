# CONS-32 processor RTL

The processor boots a writable microprogram and runs packed native instructions.
The production control image used in simulation is `build/native-stack-v6.c32u`.
The [processor specification](../../spec/microarchitecture/processor-v1.md) defines the
edge behavior and the [microcode format](../../spec/microcode/format-v1.md) defines the encoding.

The [MiSTer main RAM controller](../memory/README.md) serves the CPU bus from external SDRAM.

## Datapath

The sequencer owns the control and dispatch stores, A and M scratchpads, ALU,
and micro-return stack. The native fetch unit tracks instruction addresses and
operands, invalidates prefetched bytes on overlapping writes, and dispatches native
instructions and vectors. The context unit records interrupt enable, clock-latch
state and the first and most recent faults.

The 64-slot resident data stack addresses depth `n` at `((DSP >> 2) + n) & 63`.
A separate TOS register allows an exchange to update TOS and an indexed slot on
one rising edge. The resident slots use Cyclone V distributed RAM with a shared
write address and independent asynchronous reads for NOS, indexed access,
pop and bus transfers. A store that also changes a resident word forwards its
merged value immediately. A free write edge drains it to the RAM copies.
Indexed writes use the depth before a push or pop. The stack
unit also tracks RAM spill and fill boundaries, native return-stack bounds,
and byte-lane coherence. The bus unit arbitrates the pending transfers with
explicit memory operations and prefetch. See [ADR 0033](../../archive/adr/0033-stack-exchange.md).

## Connecting the 85-pin interface

The `cons32_processor` top level has two shared 32-bit buses and 21 single-bit
signal equivalents. The separate internal CPU datapath lives in `cons32_cpu`.
The simulation wrapper in `fpga/test` can inspect its state.

| Signals | Bits | Purpose |
| --- | ---: | --- |
| `address`, `data` | 64 | Bidirectional memory and maintenance buses |
| `clk`, `reset`, `irq` | 3 | Rising-edge clock, synchronous reset, interrupt level |
| `bus_command`, `bus_lanes` | 6 | Idle (0), read (1), write (2), and four byte enables |
| `bus_ready`, `bus_reply` | 5 | Complete the request. Reply 0 means success, 1–7 carry the specified refusal reason, 8–15 indicate error |
| `deny_own`, `deny_prefetch` | 2 | Arbiter inhibits new CPU-owned or speculative requests |
| `host_command`, `program_accepted` | 4 | Select maintenance and sample acceptance of a program-store write |
| `stopped` | 1 | CPU entered Halted or Faulted |

With `host_command=0`, the CPU drives the address of each active transfer and
drives data on writes. The memory endpoint drives read data and samples writes
on the rising edge with `bus_ready`. It counts any wait edges locally. Both
buses are released when idle. Byte transfers use an aligned address.

For maintenance, the host sets a nonzero command and drives the buses before the
rising edge. The CPU releases its bus drivers, presents an idle command, and
holds the execution clock count and any outstanding request. Returning to command
0 resumes execution. The host releases the buses before the CPU resumes driving.

| Host command | Address | Data | Effect on the rising edge |
| --- | --- | --- | --- |
| 1 | Unused | Unused | Hold |
| 2 | Control-store index | Low 32 bits | Stage a control word |
| 3 | Same control-store index | High 32 bits | Commit a valid word when the preceding edge staged its low half |
| 4 | Dispatch index | Target | Write a dispatch entry |
| 5 | Start address | Length in bytes | Invalidate overlapping prefetched instruction words |
| 6, 7 | Unused | Unused | Reserved, hold |

Sample `program_accepted` on the commit edge. Program the stores under reset
or at the specified stopped or reset-fill boundaries. Control indices are
0–4095, dispatch indices are 0–1023, and dispatch target 4096 means unset.
Warm reset retains both stores. The first execution clock fills the MIR.
Command 5 implements the C model's external-write hook for the two-word
instruction prefetch queue. The 64-entry data-stack buffer follows its own
spill, fill and coherent-store rules.

## Verifying execution

From the repository root on little-endian Linux, run:

```sh
sh fpga/test/test.sh
```

With Icarus Verilog installed, the same runner also checks four-state bus release,
read/write turnaround, interrupted programming pairs and held transactions.
The runner uses Verilator, Clang, a C++ compiler and the repository's native
assembler and compiler. Set `ODIN` to the Odin executable when it is outside
PATH. Optional `REF_ROOT` selects a reference checkout of the same revision.

The harness drives the C reference and RTL from the same image and bus replies.
It compares architectural state, scratch and stack registers, bus requests,
and edge events through the terminal clock. Component fixtures exercise bus
waits and refusals, coherent writes, packed fetch, returns, interrupts and
faults. Native guests cover near and RAM-backed stack exchange, stack
underflow and a compiled recursive C function with byte loads and stores.
See the [test programs and runner](../test).

## Four-channel list bus arbitration

The standalone `cons32_list_bus` arbitrates one physical bus on each advancing
16 MHz CPU edge. The CPU retains its logical request during a certified graphics
lock loan. A timed write or critical refill can borrow the port. Its completion
returns the port to a surviving CPU request, with its logical wait count intact.
Ordinary waits hold the current owner. Normal list fetches and transfers require
an idle presentation and rotate after eight grants per eligible channel.

The request producer supplies eligible timed, critical and urgent candidates after
sampling the current response. It supplies normal candidates after the local list
decode. Timed eligibility includes the reservation window. The CPU supplies its
post-arbitration busy state and a terminal-edge indication. The physical master
selects the grant on that edge and first presents it on the next edge.
A post-tick cancellation drops a stale list request before it can present.
The list decoder, device endpoints, and their integration into the MiSTer
bring-up image are separate work. [Bus v8 edge order](../../spec/bus/memory-v8.md)

Run the standalone checks and fit from the repository root.

```sh
sh fpga/test/list-bus-test.sh
quartus_sh -t fpga/test/fit-list-bus.tcl /path/to/new-build-directory
```

The arbitration test compares 33,024 edges against the production C arbitration
code with controlled requesters. A second test runs identical microcode on the
C machine and RTL CPU, with candidate requests and endpoint responses supplied
by the C machine. Four channels fetch lists from RAM. A timed sound-register
write borrows a certified graphics lock, and the original CPU store completes
once after reissue. The physical bus, owner, wait count, CPU event, micro-PC and
phase agree through HALT on edge 206.

Quartus Prime Lite 23.1std.1 build 993 fitted the standalone block in 250 ALMs
and 105 registers on the 5CSEBA6U23I7, with zero M10Ks or DSPs. At 16 MHz the
worst internal setup and hold slack were +57.740 ns and +0.167 ns. The fit used
one physical clock pin and 302 virtual interface bits.

## Fitting the standalone CPU

Use a fresh build directory for each Quartus run.

```sh
quartus_sh -t fpga/test/fit-cpu.tcl /path/to/new-build-directory
```

The script fits the 85-signal package-style interface on the DE10-Nano Cyclone V
5CSEBA6U23I7 at a 16 MHz CPU clock. The clock uses V11. Quartus places the
remaining pads for this standalone measurement. The fit checks internal timing.
A MiSTer board build needs its wrapper, memory and peripheral connections,
board-specific pin assignments and external I/O timing constraints.

## MiSTer CPU size reference

These standalone fits used Quartus Prime Lite 23.1std.1 build 993, a
5CSEBA6U23I7, and the same 62.5 ns clock constraint. Each exposes its CPU
ports on physical I/O. Only the clock pin was fixed. The table measures
resource use at that clock constraint. Instruction timing differs by CPU.

| CPU | ALMs | M10Ks | DSP blocks | Signal I/O | Worst internal setup / hold slack |
| --- | ---: | ---: | ---: | ---: | --- |
| CONS-32 | 4,354 | 32 | 2 | 85 | +20.156 / +0.151 ns |
| Neo Geo MiSTer FX68K | 2,089 | 6 | 0 | 80 | +48.213 / +0.138 ns |

The CONS-32 control store contains 4,096 writable 64-bit words and uses the
32 M10Ks. Its resident stack unit accounts for about 823 ALMs. Before the stack
RAM and interface changes, the standalone fit used 9,908 ALMs, including
about 4,715 in the stack, and exposed 1,296 virtual pins.

For the reference fit, compile `fx68k.sv`, `fx68kAlu.sv` and `uaddrPla.sv` with
top `fx68k`. Place `microrom.mem` and `nanorom.mem` in the build working
directory. Use the same device, clock constraint, clock uncertainty, and V11
clock assignment as the CONS-32 fit. No upstream multicycle exceptions were
applied in this comparison. The generated reference settings and reports are
under `build/fpga-test/fx68k/`. [Pinned MiSTer FX68K source](https://github.com/MiSTer-devel/NeoGeo_MiSTer/tree/ffaab14cd6cc8683bcf88b710cb7d52934f0ec68/rtl/cpu/FX68K)
