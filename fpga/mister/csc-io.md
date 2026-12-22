<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CSC 1 · physical bus and device contracts

Selected design for the compact MiSTer following [build 66](../../archive/mister-builds/compact-66.md). [Option B](csc-shared-bus.md) defines the four shared parallel MMIO slots. The [signal manifest](csc-ports.csv) fixes signal names and bit widths. The [address table](csc-map.md) fixes decode and device behaviour. The [elaborated port inventory](compact-ports.md) includes the [build 68 CPU ports](../../archive/mister-builds/cpu-ports-68.md). See the [CSC fit](../../archive/mister-builds/compact-67.md) and the [sequential fetch and ABI results](../../archive/mister-builds/compact-69.md).

## Ownership and clocks

```text
CPU, MMU → physical CPU port ⇄ CSC arbiter ⇄ list 0, list 1
                                  │
                    registered decode + response
                          ┌───────┴─────────┐
                   physical RAM cache    shared parallel MMIO bridge
                          │                 ├─ graphics → private DDR3, scaler
                   CSC memory service       ├─ sound → stereo
                     │           ↑          ├─ disk → mounted image
                 SDRAM pins   PCM port      └─ system I/O → input, timers,
                                                           console, text, IRQ
```

- **C = 32 MHz, one 31.25 ns period.** The CPU, MMU boundary, CSC, main bus, cache, sequencers, all four peripheral service ports, IRQ collection, memory frontend, loader and board-side guest logic share the same PLL output. One C edge means one rising edge. No divided service clock or alternating bus enable. The CPU owns execution, privilege, translation, virtual fault address, stack, queued instructions and request kind. No live device response enters execution.
- CSC owns arbitration, address map, one MEM transaction and one CPU request slot, physical RAM cache, boot exclusion, shared parallel MMIO bridge, memory arbitration, two lists and IRQ aggregation. Device engines retain their native clocks. G is 64 MHz for graphics and synth. M is 96 MHz for the PSX-derived controller, forwarded SDRAM clock and PCM transfers. The independent display clock stays unchanged.
- C, G and M are related PLL clocks. There are two G periods and three M periods per C. Retain the [build 66 reference](../../archive/adr/0055-compact-board-clocks.md) for comparison. This proposal supersedes its guest ratios. Change the existing guest PLL output to 32 MHz. Recheck every derived edge and clock constraint, including the pin audit. No fabric clocks or blanket timing exceptions. Opposite C edges are 15.625 ns apart.
- These are internal signal counts per cut, both directions. Each field is unsigned, indexed width−1 down to 0. A link prefix makes each wire unique. Out is relative to the first named source. Each crossing is counted once. Do not add hierarchical cuts to get FPGA pins. ALL_SLOTS fans out to GFX, SND, DISK and SYS. Each slot consumes the same 53 shared bits plus its own 35 bits. AUX rows carry only the listed non-transaction functions.

| Link | Forward direction | MHz | Out | Back | Total |
|---|---|---:|---:|---:|---:|
| CPU | CPU → CSC | 32 | 220 | 175 | 395 |
| MEM | CSC → MEM | 32 | 168 | 131 | 299 |
| MMIO | CSC → ALL_SLOTS | 32 | 53 | 0 | 53 |
| SLOT0 | CSC → GFX | 32 | 1 | 34 | 35 |
| SLOT1 | CSC → SND | 32 | 1 | 34 | 35 |
| SLOT2 | CSC → DISK | 32 | 1 | 34 | 35 |
| SLOT3 | CSC → SYS | 32 | 1 | 34 | 35 |
| GFX_AUX | CSC → GFX | 32 | 0 | 4 | 4 |
| SND_AUX | CSC → SND | 32 | 0 | 1 | 1 |
| DISK_AUX | CSC → DISK | 32 | 1 | 1 | 2 |
| SYS_AUX | CSC → SYS | 32 | 7 | 1 | 8 |
| TIME | SYS → CPU | 32 | 64 | 0 | 64 |
| PCM | SND → MEM | 96 | 54 | 34 | 88 |
| SEQ0 | CSC → SEQ0 | 32 | 74 | 103 | 177 |
| SEQ1 | CSC → SEQ1 | 32 | 74 | 103 | 177 |
| BOOT | LOADER → CSC | 32 | 70 | 2 | 72 |
| SUP | SUPERVISOR → CSC | 32 | 1 | 2 | 3 |

## CPU transaction

1. CSC parks registered `cpu_grant` high when idle. The rising C edge with run, grant and nonzero cmd is the sole acceptance edge. 0 idle, 1 read, 2 write, 3 malformed. Sample the registered physical byte address A[31:0], byte enables and data together. CPU can withdraw a speculative read before this edge. A cancellation visible before sampling suppresses cmd. If sampled cmd and grant are both active the transaction stands, including on a concurrent redirect. Grant is a reservation, never a combinational function of READY. A granted idle slot can be taken by a list on that edge if cmd is zero. CPU wins simultaneous bids.
2. CSC records the owner and payload, lowers grant and holds ownership through waits. CPU deasserts cmd after acceptance. No age, owner, decoded select or external clock state crosses to the CPU. No per-device READY feeds the CPU. No unacknowledged posted writes. An independent register operation may retire while a prefetch or list is outstanding.
3. A single registered `cpu_done` pulse delivers rdata, fault and reason together. CPU must capture it even if redirecting. On build 69 a successful RAM cache hit may grant a sequential read on that same edge, under the rules below. CPU samples an explicit response exactly once, applying its own strict-refusal and exception policy. Absent a continuation or a waiting list, CSC returns to idle for the following cycle. Keep rdata out of dispatch, multiplier operands and spill indexing. RPOP-to-PC consumes a completed word. Legal RPOP arithmetic uses a CPU operand register.
4. After acceptance, cancel means mark the CPU's outstanding fetch discarded, drain its only response and suppress all fetch and sticky-fault updates. No refetch until the canceled response is drained, even at the same address. A committed FIFO pop cannot be undone. An uncanceled prefetch error/refusal queues poison, delivered only if consumed. Preserve [native fetch semantics](../../spec/microarchitecture/native-fetch-v6.md). Explicit reads/writes cannot cancel. Never retry a peripheral transaction automatically.
5. `cpu_run` is a registered guest run enable for list issue and timer and disk progress. High through bus waits and interrupt sleep. Low at terminal halt/fault and during boot. It does not gate clocks, interrupt capture, completion drain or SDRAM refresh. Drain all accepted work before parking. The CPU always consumes completion and services snoops even after run falls. Hold disk/timer advance through the final accepted transfer. For each bank drive advance during ordinary run or a pending completion, so its complete pulse always has advance. Inhibit fresh list issue while parked. No asynchronous device can reset the CPU. Board supervision handles boot and reset separately.

### List scheduling and coherence

Each SEQ bank owns its registers, progress and six instructions END, MOVE,
COPY, SIGNAL, LOOP and JUMP. An ordinary command offers idle (0), read (1)
or write (2) with a physical address. Arbitrate the two banks round robin.
Latch the selected offer before accessing memory. Keep the owner through
waits and deliver completion exclusively to that bank. Only the CPU can
access list controls. A fault or refusal fails the operation.

### Paired COPY in [build 74](../../archive/mister-builds/compact-74.md)

The sequencer reads the descriptor once. For each eligible line it offers
command 1 with `burst=1`, source on `address` and destination on `write_data`.
The direction bit swaps the two endpoints. Both must be aligned to 16 bytes
in main RAM and at least four words must remain. Keep ordinary per-word
ordering for prefixes, tails, differing offsets and MMIO. The sequencer's
address generator increments progress by four only after the paired write
and snoop succeed. On a failed pair, `data_in` carries the failing physical
address and the progress counter stays unchanged.

During a source read CSC can accept one CPU request. A RAM cache hit returns
the pre-store value on the next edge. Hold a miss, store or device request
in the CPU request registers through the line completion, then route it
before another list grant. This includes STOP. The source read bypasses
cache allocation. A successful destination write replaces all four words.
The ordered MEM slot owns the posted data while the CSC stages the next
line. After the snoop, a waiting aligned pair can take the next arbitration
edge and offer a CPU credit during its read. Scalar work returns through
the ordinary idle and drain sequence. Quiesce blocks new work and drains
both the current line and any accepted CPU request.

### Instruction refills

The registered CPU reply has 100 additional internal wires. No new board
pins or peripheral links are required. On a successful RAM read, `cpu_rdata`
still carries the requested word. The three words of `cpu_extra_rdata[95:0]`
normally carry lanes 1, 2 and 3, from low to high. If the request selects
one of those lanes, its slot carries lane 0 instead. The four bits of
`cpu_line_mask` always use the original address order within the aligned
16-byte line. Sample the extension with the same `cpu_done` as the scalar
reply. There is no additional handshake.

A full SDRAM line supplies all four words. On a CSC hit, each bank must
match the requested tag independently. For an instruction refill the CPU
overlays every matching dirty data-cache word, including neighbours, before
installing the valid lanes. A successful scalar response alone supplies
only its requested lane. Errors never populate the instruction cache.
Data loads retain their existing scalar semantics.

### Installed main RAM width

The tables and CSV describe the default 32 MiB build (RAM_BITS=25).
The smaller 16 MiB test profile sets RAM_BITS=24. CPU, MMIO, DMA, loader and fault
addresses remain 32 bits. Only a decoded main RAM access may select the
local RAM tag. Instructions in boot ROM keep a distinct tag. A memory
profile change requires a cold reset and a backing store large enough
for RAM, the separate PCM region and ROM together.

The dirty word tag crosses the D-cache, CPU and CSC wrapper boundaries
as physical address bits [RAM_BITS-1:11]. During a drain the CSC uses
the tag with its nine-bit word index and two zero byte bits on the same
probe edge. Ordinary victim writes use the same format. No handshake,
reset behaviour, latency or external pin changes. The 32 MiB profile
widens only this field from 13 to 14 bits. CPU to CSC totals 220 bits,
the reverse path 175, the CPU wrapper 544 including TIME and the CSC adds one input.
The private D-cache victim port and CPU probe output each add one bit.
The ordinary buses carry no extra capacity signals.

### Write-back coherence

At 32 MiB the split CPU adds 148 bits toward CSC and three in the reverse direction.
These signals stay inside the CPU port. No device link or board pin changes.
The four banks return one line per probe so a COPY can keep its existing
source read schedule.

- When CSC asserts `cpu_probe` with CPU grant withdrawn, `cpu_snoop_addr`
  supplies the physical address. The falling edge samples the cache. On the
  next rising edge CSC consumes `cpu_probe_data` and `cpu_probe_mask`.
  Each set bit selects one matching dirty 32-bit word. Both lists use this
  path for instructions, descriptors and scalar reads. For a burst, retain
  the selected words and fill only the other lanes from memory.
- During the CPU credit on a COPY read, `cpu_snoop_line` reserves the
  destination line. The CPU defers new dirty evictions until after the
  transfer. This prevents an older victim write overtaking the DMA result.
- After a successful RAM write, update the shared cache and hold
  `cpu_snoop_valid` and the exact destination address until `cpu_snoop_ready`.
  Invalidate matching data words only, one for a scalar or four when
  `cpu_snoop_line` is asserted. Invalidate the aligned instruction line
  in both cases. Preserve other tags and adjacent dirty words. No CPU
  acceptance or completion during notification. Failed transfers and
  MMIO writes do not invalidate CPU data.
- On supervisor takeover, wait for outstanding work, then scan indices
  while `cpu_dirty` is high. `cpu_probe_dirty` reports the indexed word
  regardless of tag. Combine `cpu_probe_tag` with the index for its physical
  write address. Assert `cpu_probe_clean` only after successful acceptance
  by the ordered memory service. A fault leaves the word dirty for retry.
  Withhold `sup_quiesced` until no dirty words remain. Cold reset discards
  state. This contract covers physical guest RAM and both CSC list engines.

### Sequential read on completion, build 69

Build 69 used a 72/72 bit physical port before the write-back extension. The current wrapper has 256 inputs and 223 outputs including programming, control and status. The one-bit continue_fetch offer is valid only on a live prefetch completion when the bus unit selects the next sequential prefetch. This is a transaction offer. No queue index, dispatch state or microcode crosses to CSC.

- The split CPU with local I-cache never chains a request on its own
  refill edge. The cache decides whether it needs another word after
  installing the reply. The continuation protocol below applies to
  the sequential fetch unit.
- At C0, accept the registered byte address. The wrapper prepares the next address four bytes ahead. For an idle CPU hit the CSC registers the reply at C0. For a continuation hit it registers the reply at C1. Only successful full-word RAM hits below the last RAM word are eligible.
- At the following rising edge, consume the old reply. CSC may assert grant during done if eligible, with no pending list, reset, sweep or supervisor hold. The wrapper presents command 1, lanes 15 and the prepared address on a continuing read. Sample exactly once under the ordinary run, grant and command rule. CSC runs the normal lookup and full decoder for the new word. A miss waits on memory. No second transaction is outstanding.
- The CPU retains the two-word queue and explicit access priority. A redirect, sleep, terminal edge, cancellation, fault or full queue suppresses continuation. A new request generated by a redirect or explicit access waits for normal acceptance. No address prediction crosses the RAM boundary. Stale replies are drained even after a redirect to the same address. Recognize the first cycle after same-edge acceptance separately from a later cancellation.
- A waiting list reserves the drain turn before another fetch. The CSC samples
  list priority into the continuation credit at the RAM hit. Only an ordinary CPU hit can
  issue continuation credit. A hit during COPY uses a separate registered reply.
  Live list state must never drive a grant, MEM request or loader response. Registered responses, list store snoops, CPU write invalidation and BOOT exclusion retain their original ordering. Cold or guest reset clears the outstanding transaction and continuation eligibility. No device command or write can use this optimization.


## Main RAM service in [build 71b](../../archive/mister-builds/compact-71b.md)

At the falling C edge in IDLE, read the cache with the registered CPU address.
At the rising acceptance edge an aligned, enabled RAM miss or store may start
MEM. Retain its payload through completion. A cache hit suppresses MEM. Only a
successful full-word reply can validate a cache line. Build 73 replaces the earlier
word stream with a bounded physical line refill. The [PSX port](../memory/compact/cons32_psx_port.sv)
fetches the next line within a 2 KiB stripe after consecutive line reads
and a scalar RAM store. A matching store, including a masked write,
invalidates the line. PCM and demand take priority over starting a refill.

## Registered service at 32 MHz

Use [the slot protocol](csc-shared-bus.md#edge-rules). A C register drives the shared request and one select. The slot samples once. A waiting slot keeps its local operation pending with select low, then registers exactly one response. CSC captures the saved slot's reply on the next C edge and the owner consumes the registered completion one edge later. One clock removes the need for request toggles, echo bits, phase markers and clock-domain synchronizers between the CSC and slots. Retain both register boundaries.

MEM and BOOT retain their separate held-request handshake at C. Keep payload stable through the rising edge with req and done. CSC captures the MEM response once on that edge and deasserts the request unless replacing it with another authorized beat. For successful list stores, launch a snoop and complete only after CPU acknowledgement. For an ordinary CPU RAM request in IDLE the target is C0 acceptance and
registered hit data, C1 CPU consumption and potential sequential read acceptance.
A continuation or list request still uses the separate ROUTE edge. The RAM hit path never crosses the MMIO bridge.

A disk or text RAM address launched at C0 can be sampled on C0 falling and register a slot response at C1. CSC captures at C2, CPU consumes at C3. Verify both 15.625 ns paths. An extra registered read stage may extend a transaction by one 31.25 ns wait. Arbitration and decode precede these examples. A slow guest request occupies the sole guest slot. Frame output, IRQ capture, synthesis, disk host service, input, PCM fetch and refresh must continue independently.

### Ordinary CPU RAM access

The CPU and slot port inventories stay fixed. For an idle grant the CPU
presents registered address, lanes, command and store data for a full C period.
The CSC reads the existing cache on the intervening falling edge. At C0 the CSC
checks run, grant, aligned full physical RAM address, command and lanes. A hit
registers a masked response. For a miss or store the MEM handshake starts at C0
using that same CPU payload. Only a legal RAM request takes this path. Continuations,
list requests, ROM, faults and MMIO use the saved request and normal decoder.

The compact main RAM slot can accept a store immediately. A busy slot delays
acceptance. On a wait the CSC holds the captured payload until MEM completes.
On success it caches the full word or invalidates the index on a partial store.
No store is posted before slot acceptance. The CPU samples the registered reply
one edge after completion. Boot stores use the same registered RAM slot, with
ROM upload waits unchanged. Check the 15.625 ns cache paths in TimeQuest.

### Physical RAM lines in builds 73 and 74

The compact sequencer presents COPY operand bits 8 and 9 on the existing
DMA data port on the dispatch edge. They fix the effective read and write
address respectively, after applying descriptor direction. Either bit
requires scalar operation even when both endpoints are aligned RAM.
Descriptor fetches still advance. The legacy sequencer disables these
flags. There are no changes to the bus pins.

A MEM line request sets `mem_burst` and supplies a 16-byte aligned RAM address.
The lowest addressed word uses the existing data pins. Bits 31:0, 63:32
and 95:64 of each extra data bus carry the following three words in order.
All lanes are enabled. Every scalar main RAM read miss fills four independently tagged
banks. Only aligned RAM COPY groups may write a line. A scalar request,
including a descriptor read, still returns one word to its requester.
[Build 73](../../archive/mister-builds/compact-73.md) uses separate read and write grants. Build 74
pairs them inside CSC using the same device, CPU, list and MEM ports.

### Rates inside devices

- SYS accepts bus requests on every eligible C edge. Preserve existing timer units with a local enable once per two advancing C edges. Reset the divider on guest reset and define the second advancing edge as the first tick. Period writes and timer acknowledgements commit on that tick, waiting if required. IRQ registers and other devices never wait for this enable. Count CPU cycles at 32 MHz separately.
- Rebase [PCM sample timing](../sound/compact/gus12.sv) to 44,100 ticks per 32,000,000 C clocks. One implementation adds 441 modulo 320,000 with a 19-bit accumulator, asserting one tick on wrap. Preserve the sample rate through bus waits. Rework the [synth handoff](../sound/compact/cons32_audio_endpoint.sv) for two G edges per C instead of four. Transfer each tick and program write once and return stable data. Preserve ordering when a write collides with a tick.
- Rework the [graphics adapter](../graphic/compact/cons32_video_port.sv) for two G edges per C. Separate MMIO acceptance from the frame timebase. For a refresh accumulator advanced once per C, add 3 modulo 1,600,000 (21 bits) for 60 Hz. Preserve deferred-blank handling. The 64 MHz render and scanout work remains independent. Never acknowledge the same slot twice on the two G edges. Transfer each IRQ event once into C.
- The MiSTer host interface, input adapters, disk buffer port and file strobes currently use [the guest clock](compact/emu.sv). Validate them at C with one capture per host beat and existing host wait semantics. Synchronize any remaining external inputs at the board boundary.

## Memory service, boot and reset

**MEM in the link table names the CSC request port only.** [Build 73](../../archive/mister-builds/compact-73.md) changes the physical memory clock but leaves the guest and slot service clocks unchanged.

| Memory path | Build 66 | Build 73 |
|---|---:|---:|
| CPU-side request, reply and RAM cache | 16 MHz | 32 MHz |
| SDRAM controller and PCM memory service | 128 MHz | 96 MHz |
| External SDRAM_CLK at the module | 64 MHz | 96 MHz |

[Build 80](../../archive/mister-builds/compact-80.md#sdram-timing-model) adds a phase-shifted 96 MHz
PLL output for the forwarded clock only. The controller, DQ capture and
PCM service continue to use the unshifted memory clock.

The controller gets three M cycles per new guest cycle, down from eight. A bus transaction may span multiple guest cycles. Hold the request until completion without changing SDRAM command or data timing.

**RAM hit and miss.** Keep one physical 8 KiB direct-mapped data array in CSC at C. Index A[12:2], tag A[RAM_BITS-1:13] plus valid after checking A[31:RAM_BITS]=0. CPU and lists share it. Move the cache from [the build 66 backend](../memory/compact/cons32_sdram.sv), avoiding two incoherent copies. Return a hit through registered completion. On a RAM read miss request F lanes from MEM, fill the entire word on success, then mask the original lanes. Never cache a masked word. ROM bypasses this cache. A write uses the original enables, commits once when the controller accepts the store and preserves ordering against later reads. Install a full successful RAM write, invalidate a partial write, leave cache state unchanged on failure. No verification read. Snoop successful list stores before completing the list beat.

MEM owns initialization, refresh and physical transfers. The C side holds a request until acknowledgement. The [96 MHz controller](../memory/compact/cons32_psx96.sv) uses CL2 with BL2 reads and single-column writes. Capture initialized for boot supervision. MEM done on a successful write transfers irrevocable responsibility to the memory controller. Keep its accepted queue and all data beats alive through guest reset. Service older writes before a later read or BOOT access. If that cannot be guaranteed, delay MEM done until both beats drain. Only cold reinitialization may discard them.

**PCM.** SND is also a master on the CSC memory service's independent M-clock sample port. Only this port maps the separate 4 MiB sample partition. On a rising M edge with valid and accept take one 20-bit word index (32-bit data at byte offset word × 4) plus write and data. Source holds them until accept. A write completes at accept. A read waits for one reply with valid rdata. Ignore the controller's auxiliary reply after writes. Keep one read outstanding. Sample RAM is at physical SDRAM offsets 02000000–023FFFFF after 32 MiB of main RAM. ROM backing occupies 02400000–0241FFFF. The production build requires at least 36.125 MiB of usable storage with the dual-chip SDRAM layout. PCM addresses are 22-bit byte offsets or 21-bit indices for 16-bit samples. The 32-bit upload port wraps only after offset 003FFFFC. No CPU alias. Preserve refresh and bounded sample service while guest MMIO waits, including a sound request waiting for its own sample data. No bus lock may hold this port off. Verify worst sample deadline under continuous CPU and list traffic.

**BOOT.** Firmware uploaders own file parsing. Supervisor drains guest traffic, blocks grants and selects BOOT in the C-side memory mux. Require MEM initialized. Only the ROM uploader may set rom_upload and then only for a full FFFE0000–FFFFFFFF address. Other BOOT writes target main RAM. Sample one beat on req and done. A continuous req with changed payload after done denotes a new beat, including native clearing. Fault aborts boot. Retain exclusivity until the last write drains, even after download drops. Sweep cache valid bits before CPU release. Loader file strobes at C must become exactly one control or dispatch RAM write at C. Hold one word through acceptance and apply host backpressure. No guest MMIO path to the loader.

**SUP.** The board supervisor is outside CSC. Its three registered C wires are separate from guest traffic. The supervisor owns reset and boot_hold. It samples the existing warm request, host download intentions, loader hold_cpu and loaded status at C. Host backpressure starts at upload intent, before accepting file data.

1. Assert sup_quiesce and boot_hold together before a planned guest reset or BOOT transfer. Boot hold inhibits new work, never response or snoop drain. An acceptance on the edge that first raises the request remains binding. CSC parks grant, blocks new list offers and closes guest admission. Do not deassert CPU completion service until quiesced.
   The supervisor samples stop into parked on clk_c. This is the common
   source of sup_quiesce and boot_hold. A transaction accepted on that
   sampling edge still owns its reply. The host must hold its first
   transfer while file_wait is high.
2. Assert sup_quiesced only after all guest traffic, including list completions and snoops, is safe. A snoop acknowledgment guarantees the merge cannot be lost. Hold the indication while quiesce stays high. BOOT may now take exclusive memory ownership. BOOT activity does not revoke guest quiescence. The loader separately tracks its own final done.
   CSC registers the idle, clean acknowledgement. A failed write-back
   keeps this low. The supervisor samples the acknowledgement before
   asserting guest reset and granting the loader. Only cold can assert
   reset directly. Withdrawal of quiesce revokes BOOT immediately.
3. Keep the SUP and BOOT paths live under guest_reset. On cold start initialize quiesced with guest admission blocked. Invalidate the cache on entry and sweep after the last upload. Release guest_reset with quiesce and boot_hold still high so C/G/M adapters can initialize. CSC raises sup_start_ready only when BOOT is idle, cache is clean, MEM initialized and bridges ready including the first GFX start indication. Invalidate readiness on new upload or reset. Start readiness is a latched boot condition, never a running CPU hold.
4. Once loaded, loader idle and sup_start_ready, release quiesce and boot_hold together. Registered grant returns after release. The supervisor handles an explicit forced reset by the paired reset procedure below. Do not wait for a graphics start while holding graphics in reset.

**Reset.** All named resets active high. Board supervisor asserts cold on loss of lock, releases synchronously per domain and initializes selects, pending bits, grants, completions and snoop state consistently. Before warm reset or upload, block fresh issues, complete accepted effects, drain outstanding replies and the merge slot, then reset both ends of each bridge together. If a stalled device requires forced reset, reset its entire adapter pair, invalidate outstanding guest work and suppress stale replies until the device and bridge have both returned idle. Never replay an accepted write. Keep memory refresh alive. Drain abandoned SD acknowledgements in the disk host FSM. Reset stops guest traffic but permits BOOT after memory initialization. Release run after valid program load, memory initialization, cache sweep, adapter readiness and one latched graphics start indication. Subsequent graphics readiness changes cannot reset or stop the machine.

## Other pins and wrapper accounting

The CSV enumerates the actual transaction and event ports. Below are the additional infrastructure and private ports. Each clock and reset is one bit. Falling-edge RAM reads use the same clk_c input. The PLL supplies clk_c, clk_g, clk_m, clk_pin and video_clk. The board supervisor supplies active-high cold and guest resets. Cold is synchronized locally, as is guest reset where a block spans domains. The CSC fabric itself consumes clk_c, cold and guest_reset (3) in addition to the SUP link. The shared bridge is part of CSC. The pending-owner register is private to CSC. Immutable links to the board remain outside the CPU transaction interface.

| Wrapper | Link bits | Additional bits and direction | Total |
|---|---:|---|---:|
| CPU | 395 + 64 TIME | in clk_c, guest_reset, boot_hold, control_we, dispatch_we, program_addr[12], program_data[64]. Out program_accepted, phase[3] to board status only | 544 |
| MEM | 299 + 88 | in clk_c, clk_m, clk_pin, cold, guest_reset, local age[2]. Out SDRAM clock, RAS, CAS, WE, CS, A[13], BA[2]. Inout DQ[16] | 430 |
| GFX | 88 + 4 | in clk_c, clk_g, cold, guest_reset, ddram_rev[66], scaler_rev[2]. Out ddram_fwd[112], scaler_fwd[77] | 353 |
| SND | 88 + 1 + 88 | in clk_c, clk_g, clk_m, guest_reset. Out left[16], right[16] | 213 |
| DISK | 88 + 2 | in clk_c, guest_reset, mount, readonly_image, image_bytes[64], ack, buffer_wr, buffer_addr[8], buffer_data[16]. Out sd_lba[32], sd_rd, sd_wr, buffer_q[16] | 234 |
| SYS | 88 + 8 | in clk_c, guest_reset, video_clk, push, event_word[32]. Out text_selected, hs, vs, de, rgb[24] | 160 |
| Each SEQ | 177 | in clk_c, guest_reset | 179 |
| Combined loader | 72 + 79 CPU programming | in clk_c, cold, initialized, download, native_dl, rom_dl, wr, file_address[27], file_data[16]. Out stall, hold_cpu, loaded | 204 |

The graphics controller starts in RESET, then waits in INITIALISING until
DDR startup, scratch, editing, Copper, display and palette report completion.
These startup indications stay asserted until local reset. Only the rising
graphics edge that samples all six sets RUNNING. That state bit supplies
GFX_AUX initialized and authorizes subsequent MMIO and display ticks.
The address claim remains visible during startup. The bus holds a pending
request until normal acceptance. Local reset clears RUNNING, cancels a
partial request and restarts initialization. The CSC already latches the
first startup completion for each guest boot. A video-only reset therefore
leaves the rest of the machine running. The GFX port remains 353 bits.

The graphics fabric and DDR bridge arm locally on the first clock after
reset releases. The bridge must clear VRAM before it can signal startup
completion. Waiting for RUNNING there would deadlock startup. Reset
disarms both ports immediately, suppressing acceptance and DDR strobes.
The four requesters clear their own state. Reset does not participate
in priority selection. A queued offer cannot survive the restart.

A palette transaction uses its own address, lane, command and busy
checks. Upload FIFO space and edit stalls cannot gate the RAM write.
Scanout cancellation clears the pixel valid bit even if the RAM read
finishes on the same edge. The output holds a stalled pixel until it
is consumed or cancelled.

GFX_AUX carries the graphics startup indication and IRQ events. SND_AUX and DISK_AUX carry IRQ events. DISK_AUX and SYS_AUX advance are C-domain run enables for disk and SYS. SYS derives the local timer tick from its run enable. CSC collects the six external event bits and forwards them on SYS_AUX. SYS owns the IRQ registers and returns the enabled IRQ level. See [event ordering](csc-map.md#sound-interrupt-and-lists). Internal SYS paths to the five functions are private. The text mirror receives one successful text write and the board mux receives text_selected.

TIME carries the machine timebase ([ADR 0072](../../archive/adr/0072-machine-timebase.md)). SYS counts its timer ticks in a 64-bit register and drives it to the CPU. Only the CPU clock context reads it. It is registered and carries no transaction state, so the CPU transaction rules above still hold.

The combined loader's initialized input comes from MEM and the supervisor incorporates hold_cpu into boot_hold. A supervisor port budget for this function is 14 bits. Inputs are clk_c, cold, warm, download, native_dl, rom_dl, hold_cpu, loaded, sup_quiesced and sup_start_ready. Outputs are sup_quiesce, guest_reset, boot_hold and the host wait contribution. The board combines the latter with loader stall. The supervisor keeps this boot status flow separate from guest MMIO. LOADER produces address, data and both programming strobes and consumes program_accepted. For graphics the packed DDR3 and scaler member lists are unchanged in [v2_review_pkg](../graphic/compact/v2_review_pkg.sv#L292-L318). Host SD, keyboard, stereo and video payloads retain the [board protocols](compact/cons32_machine.sv). Input push samples one event at C, disk data uses the SD acknowledgement window, audio publishes stereo on sample ticks and the video mux changes selection in blank. These data paths never enter the physical CPU read mux.

Compare like-for-like boundary cuts with build 66. The CPU's whole block previously included 367 bits including diagnostics. GFX had 373, SND 204, MEM 234, DISK 267 and each sequencer 178. Narrower counts also reflect removed probes or unused legacy inputs. These are logical module bits, not ALM savings. The earlier full-board fit used 145 physical pins and zero virtual pins. Builds 73 and 74 have no fit results. See [the resource comparison](../../archive/mister-builds/compact-67.md#area).

## Review gates before a board build

1. Compare elaborated port directions, widths and names with the manifest and infrastructure table. Fail missing or zero-match checks. Enumerate all mapped words, adjacent holes, wrong upper bytes, all lane masks and owner changes. In particular distinguish 0005A004, 0105A004 and F005A004.
2. Assert one-hot delivery, stable payload on waits, exactly one effect and one completion, no canceled reply reuse, no unauthorized device requests and no progress before snoop. Cover a CPU bid racing a list, FIFO pop with host push, signal versus ACK, frozen graphics FIFO, same-address prefetch replacement, pending byte merge, HALT during DMA and reset on each bridge edge.
3. Exercise both timer phases, ROM, boot clears, cache partial misses, back-to-back sample writes/reads, SDRAM refresh, disk busy and host abandonment. Check boot at identity mapping and a translated fault with no physical transaction. Verify a one-cycle select followed by multiple wait cycles and one completion. Check 44,100 sample ticks, 60 unobstructed frame intervals and 16,000,000 timer enables over 32,000,000 advancing C cycles. Verify ROM and split-word RAM responses at every reachable M phase.
4. Require structural and post-route isolation from all live device data, faults and waits to CPU operands, MUL, dispatch, stack slot and reset. Check all related clock pairs for setup and hold. Preserve the SDRAM pin audit. Compare board resources and measured stalls against build 66.
5. Changing the CPU frequency and acknowledgement schedule affects observable timing. Update the clock ADR, bus timing specification, core cycle counters, emulator and lockstep tests together before shipping. Record 32 MHz CPU time separately from legacy timer units. Both the clock change and the cache hit schedule need a fit and hardware confirmation.
