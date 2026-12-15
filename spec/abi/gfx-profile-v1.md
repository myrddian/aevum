<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Graphics V2 host profile v1

This optional [ABI v22](c-odin-v22.md) observation records a **started** frame, including a
restart of the active set. Capture occurs when the simulator applies the memory effects.
A running frame can appear before completion or be absent while waiting for a page. Validation, timeline queries, deferred starts
and waiting for publication produce no records. The capture and replay estimates have no path
back into the machine. They have no MMIO address, interrupt, snapshot field or replay input.

## Using the tools

- Pass `--gfx-profile path.jsonl` to the monitor on V2, with a run budget long enough for
  a frame's memory effects. The monitor writes one object per retained frame, oldest first. No frame is an error.
  The same switch on `cons32-gfxdiff` records the second machine and prints checkpoint to frame
  mappings. The timeline still describes the selected set at inspection time.
- In standalone or attached MCP, call `gfx_profile` with `{"action":"start"}`, run the machine,
  then call `{"action":"read","back":0,"first":0,"count":16}`. The three integers are optional.
  `back` counts from the newest frame (0–511). `first` indexes both the command and band arrays
  from zero (0–4096). `count` is 1–16. The reply includes `first`, `band_count` and `profile`.
  On V2 an optional `warning` identifies the most expensive scalar COPY by VRAM traffic
  when it moves at least 528,384 bytes (4,096 ordinary pixel copies). It gives the list
  word and traffic even when that command is outside the requested page. The 0.78%
  figure describes useful bytes per 128-byte read, independent of elapsed time.
  Page until both arrays end, using `profile.commands` for the event count. Pause a live desktop
  to keep `back` stable while paging. Reading leaves the capture and machine clock alone.
  Start again to clear history. `{"action":"stop"}` releases it. Reset and restore clear history.
- `PATH="/usr/bin:$PATH" make bench-pp-v2` runs the measurement suite. The table and
  `build/pp-v2/*.jsonl` use the same records. The table's draws exclude clipped or disabled draws.
  A dash means no denominator. `requested_sources` counts the union of VRAM LOAD source byte intervals
  in the frame, even if the same addresses hold different data later.

## Capture storage

Use [cons32_machine.h](../../hardware/include/cons32_machine.h). The caller supplies a dedicated
zeroed buffer of `cons32_gfx_profile_size()` bytes aligned to 8, owned by one machine. The
`cons32_machine_step_profile` and `cons32_machine_run_watched_profile` forms append that pointer
to the corresponding v22 arguments. NULL disables capture. Existing entry points take no buffer.
Keep it alive during calls, read between calls and zero it to start over. Storage holds up to
512 frames and 65,536 events. Each capture reserves room for 4,096 commands by evicting whole
oldest frames. Compare `captured` with `kept` to detect lost history.

`cons32_gfx_profile_read(profile, back, summary, words, capacity)` returns zero for a missing
frame, otherwise its command count. Provide nine u32s for the summary and space for `capacity`
records of 36 u32s each. It copies up to that many records. A zero capacity permits NULL words.
The header in order is `captured, kept, frame, commit, blank, cost, unique, commands, phase`.
`frame` is FRAME_STARTED, `commit` is FRAME_COMMIT at start, `blank` is the starting VIDEO_FRAME
and `cost` is FRAME_COST. The refresh accumulator `phase` disambiguates starts in the same
interval. JSON reports `start_edge = (blank × 16,000,000 + phase) / 60` up to blank-counter wrap.
JSON adds `config` with device selection and memory sizes in bytes, and
`tram_ways` with the live managed cache associativity. The monitor and
gfxdiff accept `--tram-ways 1|2` on a fresh V2 machine. The default is two.
Restore uses the saved choice. The PP and TRAM benchmarks accept
`TRAM_WAYS=1` for the direct-mapped baseline. The replay sweeps both
policies independently of the live selection.

The raw record is the JSON event's `work` in the following order. All counters are unsigned.
An event also carries the opcode name, residual cycles and two host issue estimates.

| Words | Fields | Meaning |
| --- | --- | --- |
| 0–3 | index, opcode, band, edges | List word index, opcode, frame-wide band ordinal from one (zero outside), command charge |
| 4–7 | vram, lines64, first, end | Charged VRAM bytes, row line count, half-open output byte interval of a nonempty draw |
| 8–11 | slot, groups, pixels, writes | First program slot, clipped four-pixel groups, active pixels, pixels with a committed OUT |
| 12–15 | issued, fetch, alu, cycles | Group words, non-NOP FETCH and ALU slots, PP cycles charged |
| 16–19 | word_cycles, input, map_bytes, rowtab | Per-word sensitivity, successful logical input, map and row-table bytes |
| 20–23 | dst, unique, input_extra, map_extra | DST bytes, distinct sampled locations, extra input and map rounds |
| 24–27 | tex, tile, spr, affine | Group FETCH counts by operation and affine coordinate mode |
| 28–31 | reg, bypass, load, store | Register coordinates, same-word FETCH to ALU dependencies, LOAD and STORE including ENDB bytes |
| 32–35 | base, stride, width, rows | Resolved VRAM byte geometry of LOAD source or ENDB destination |

## Accounting

For managed samples, `unique` counts distinct cache byte positions modulo
each configured capacity. The command's `vram` includes charged fill bytes.
The PP benchmark's `fill_B` is the sum of DRAW, DRAWD and LOAD VRAM bytes
less explicit `load`. A hint records its requested source geometry even
when dropped. Each charged line adds two to `lines64` and eight setup
edges to the triggering command. The rate term remains at frame level.
The active timeline groups all fill charges into its two memory spans.

- The event stream follows executed list order including repeated indices, excluding skipped
  instructions. `total.edges` sums command charges. The [cost model](../graphics/command-list-v1.md#frame-cost)
  adds 64 + 4,096 + ceil(vram / 8) once. `bands[i].work` covers band i + 1 through ENDB,
  with one edge from BANDS per band. Shared frame charges and commands outside bands stay separate.
- For a draw, `cycles = issued × max(word charge)`. The sensitivity `word_cycles` sums individual
  word charges across groups. Neither is a physical timing measurement. Busy fraction is
  `cycles / (4 × edges)`, substituting `cost` for frame edges. `idle` is the remaining quarter
  edges, including setup, rows and rounding, plus other commands and memory at frame level.
  Time waiting for the next vblank lies outside C.
- Lane utilisation is `pixels / (4 × groups)`. Slot occupancies are `fetch / issued` and
  `alu / issued`. Count instructions even when predication suppresses output. `writes` measures
  the latter separately. Slot counts are grouped, sampled byte counts are per active lane.
- Sampled bytes are `input + map_bytes + rowtab`. Count each successful byte read, including
  repeated map entries and packed texels. Divide by `unique` for reads per distinct TRAM byte
  location, or by `load` for reads per byte brought in this frame. Distinctness is scoped to
  the draw or entire frame, separates input from map and ignores overwrites. DST reads the
  output buffer separately. Warm frames can have reads with zero LOAD.
- `lines64` sums aligned 64-byte lines touched per row of LOAD and ENDB without combining rows.
  A hypothetical port test coalesces identical addresses within one group and word, then assigns
  input bytes by offset mod 4 and map entries to a separate port. Extra rounds count service
  beyond the first on the busiest input bank and on the map port respectively. ROWTAB is excluded.
  Neither count models a DDR controller, a cache or elapsed stalls.

## Host scheduling experiment

[The scheduler](../../simulator/machine/gfx_schedule.odin) replays events from time zero with
one or two workers. It issues whole nonempty draws in order, spends four CP edges on issue,
then assigns the remaining row and group charge to the earliest available worker. It assumes
private draw state and enough ports. State and flow commands can run while workers render.
All transfers, band boundaries, FENCE, SIGNAL and END drain outstanding work. This is one
conservative schedule consistent with the [ordering rules](../graphics/command-list-v1.md).

`one` and `two` report edges. Each issue attributes a wait for intersecting output intervals
(including row gaps) to `hazard`, then any remaining worker wait to `capacity`. A barrier wait
is `drain`. Band totals attribute waits to the command that waited. Events give worker (0 for
CP), start and finish before shared frame charges. `second` counts assignments to worker two.
`parallel` counts edges with both workers executing. Frame `edges` restores the same fixed
and shared memory terms as C. Compare **one against two** to isolate worker count. The
difference from C also includes CP overlap. No score estimates intra-draw splitting,
cross-band pipelining, guest submission overhead or physical fit.

## Optional ordered TRAM trace v1

The monitor and `cons32-gfxdiff` accept `--tram-trace FILE` alongside `--gfx-profile FILE`.
Use separate output files. Start before the first LOAD. An aggregate profile cannot
reconstruct source addresses after software reuses a region of TRAM.

`cons32_gfx_profile_trace(void *profile, uint32_t *words, uint32_t capacity)` attaches
a separate caller-owned buffer to a live profile. Capacity is in native-endian u32s.
Use at least five words and preserve the buffer unchanged until detach with NULL and
zero. Clearing the parent profile drops the attachment. The hosts reserve 256 MiB only
when requested and export the used prefix. Overflow sets the used count to zero,
stops recording and fails export. Neither capture nor replay changes device state.

The five header words are `0x54524101`, used words including the header, input bytes,
map bytes and VRAM bytes. Each record begins with an opcode in bits 31–28 and the
address in bits 27–0. All additional fields are full u32s. Rectangles use byte units
for both pitches and width. Rows advance from the clipped first byte.

| Code | Address | Following words |
| ---: | --- | --- |
| 0 | Input texel byte | None |
| 1 | Map entry, two bytes | None |
| 2 | Input ROWTAB word, four bytes | None |
| 3 | Zero | FRAME_STARTED on entry to the effect walk |
| 4, 5 | VRAM source of LOAD into input or map | TRAM destination, source pitch, destination pitch, width, rows, inside band loop (0 or 1) |
| 6 | VRAM destination of transfer or band store | Pitch, width, rows |
| 7 | Upload word actually drained to VRAM | None |
| 8 | Zero | None. MOVE or STORE requires explicit scratch semantics |
| 9, 10, 11 | Managed input byte, map pair or row word at VRAM address | None |
| 12, 13 | LOAD hint for input or map | Same six fields as 4, 5. Ignore destination for residency |

Only successful samples appear. The order is the C walk's lane order. Upload writes
can precede the first frame. A line conservatively invalidates its destination surface,
and a conditional write invalidates its entire clipped box. Tag and version updates
occur in trace order. These records describe addresses and potential writes only.

## Optional grouped PP bank trace v1

Use `--bank-trace FILE` in place of `--tram-trace FILE` on the monitor or
`cons32-gfxdiff`, alongside `--gfx-profile FILE`. The ordered byte stream lacks
the group boundaries needed for lane conflicts. The grouped stream omits VRAM
changes and cannot replay residency. Both are host-only observations.

`cons32_gfx_profile_banks(void *profile, uint32_t *words, uint32_t capacity)`
uses the same attachment, lifetime, byte order and overflow conventions as the TRAM
trace. Supply at least two words. The CLI reserves 512 MiB on request. The header
holds `0x424E4B01` and the total used word count, including the header.

- A frame starts with `0xFFFFFFFF` followed by FRAME_STARTED. Include frames with no reads.
- In each group emit one record per TEX, TILE or SPR in program order, even if all
  lanes miss the surface bounds. Exclude NOP, DST, ROWTAB and ALU table reads.
- Record header bits 23:20 hold CM and 19:16 hold FOP. Bits 15:12 and 11:8 count
  successful map and input samples respectively. Bits 7:4 and 3:0 count distinct
  map and input addresses respectively. All counts are 0–4. Other bits are zero.
- Append the distinct **input** byte addresses, then distinct **map** entry start
  addresses as native u32s. Each space records first occurrence order. Managed reads
  use backing VRAM byte addresses and explicit reads use scratch offsets. A map sample
  covers two bytes. Duplicate samples broadcast within a group and word only.

Run `PATH="/usr/bin:$PATH" make bench-banks-v2`. For offline replay alone, run
`python3 -B tests/benchmarks/banks-v2.py build/banks-v2` after capture with the
bench executable built. Standalone synthetic cases run with `odin test tools/bankbench`.
The [layout sweep](../../tools/bankbench/layout.odin) emits one row per frame,
memory and layout. The driver checks the frame and sample counts and the original
bank-conflict counters against the JSONL. The [measurement](../../docs/research/perf-log.md#pp-tram-banking)
defines the timing assumptions and the paired layouts. No throughput threshold applies.

## Optional PP refill trace v1

Use `--refill-trace FILE` alongside `--gfx-profile FILE` on the monitor or gfxdiff.
Select just one of the ordered, grouped and refill trace formats at a time.
`cons32_gfx_profile_refills(void *profile, uint32_t *words, uint32_t capacity)`
selects this format on the grouped capture buffer. Its lifetime, size, overflow
and detach rules are identical. This observation adds no guest-facing state.

The first two native u32s are `0x52464C01` and the used word count. Frame markers
match the grouped trace. Within a frame the first word identifies the record.

| Marker | Meaning |
| --- | --- |
| `0xE0000000` | End of a DRAW, DRAWD or LOAD, including an empty one |
| `0xF0000000` with bits 21:0 supplied | Setup fill from a hint or ROWTAB. Bit 21 selects map (1) or input (0). Bits 20:0 give the VRAM line number. |
| Group header | As in the grouped trace, with input fill count in 27:24 and map fill count in 31:28. Include every issued word, even NOP and DST. After both address lists append input then map fill line numbers, one u32 each. |

Line numbers count 128-byte units. At most four input and eight map fills occur
per word. A map pair can straddle a line. Collect charged fills while visiting
the lanes, then emit each group's words in program order. The simulator's
replacement decisions stay fixed. The replay consumes map data before texels.
Keep independently requested fills of the same line, including after eviction.

Run `PATH="/usr/bin:$PATH" make bench-refills-v2` or replay saved captures with
`python3 -B tests/benchmarks/refills-v2.py build/refills-v2`. The program checks
each variant against the host profile for issued words, barrier count and total
charged fill bytes. In the CSV, `clocks` sums `issued`, `reads`, `latency`,
`dependency`, `blocked` and `drain`. The `overlap` column counts clocks that
service a read during a write. It is already included. The [experiment
notes](../../docs/research/perf-log.md#pp-bank-refill-schedules) define the schedules.

### Offline PP group replay

Run `PATH="/usr/bin:$PATH" make bench-pp-groups-v2`. To repeat just the group sweep
after the refill benchmark, run `python3 -B tests/benchmarks/pp-groups-v2.py build/refills-v2`.
The script reconstructs group boundaries from the paired JSONL without changing capture.
Its temporary `.grp` file starts with native u32 `0x47525001`. For each frame it stores
the frame number, barrier count, then three u32s per LOAD, DRAW or DRAWD in event order.
These are group count, words per group (zero for no groups) and a ROWTAB activity flag.
The decoder checks command boundaries, group lengths and frame markers.

`*.groups.csv` and `groups-summary.csv` report elapsed `clocks` for overlapping
stages. The columns no longer sum to elapsed time. `isolated` counts groups held
apart on misses or ROWTAB activity. `batches` counts sets of groups walked together,
and `launch_wait` counts clocks waiting to reuse a slot or consume a map result.
The [schedule comparison](../../docs/research/perf-log.md#pp-groups-in-flight)
holds the captured cache decisions fixed and checks the serial control against the
split refill replay for each frame and policy.

## Offline cache experiment

Run `PATH="/usr/bin:$PATH" make bench-tram-v2` for all eight Phase 1 captures, or
`python3 -B tests/benchmarks/tram-v2.py build/tram-v2` to replay existing traces.
`build/cons32-trambench FILE.tram` emits one CSV row per frame, space (0 input,
1 map) and configuration. The paired profile supplies command costs. Missing frames
and mismatched LOAD or sample byte counts invalidate the comparison.
Standalone decoder and cache checks run with `odin test tools/trambench`.

- The [replay](../../tools/trambench/replay.odin) assigns every TRAM byte its latest
  LOAD source address and timestamp across bands and frames. A later VRAM write
  invalidates overlapping lines in both caches. Refuse to project an unmapped read,
  a source written since LOAD, or a scratch transfer. A VRAM-backed sample could
  otherwise return different data. This mapping exists only in the analysis tool.
- Each cache starts cold and retains tags across frames. It has its original TRAM
  byte capacity, power-of-two line size, low block-index bits for set selection and
  direct mapping or two ways with LRU replacement. Output bands stay explicit.
  Count a demand probe per line segment in a lane read. Repeated reads in a SIMD
  group count separately. `misses` counts demand fills. `prefetched` counts
  additional lines actually fetched by hints. Count invalidations on removal.
- The control ignores every hint (0). The two-way trials eagerly prefetch each
  aligned line covered by LOAD (1) or accept only those outside a band loop (2).
  A prefetch hit refreshes LRU. There is no pinning or guaranteed residency.
  Managed samples already have VRAM addresses. Hints never install mappings.
  Live execution warms at most one empty setup line per hint.
- `comparison.csv` reports the original frame cost and `other`, computed by
  removing the live fill charges (24 edges per charged line), subtracting
  explicit LOAD charges and hint decodes, and replacing `ceil(vram/8)` with
  `ceil((vram − load)/8)`. For a line size L, `cacheN` adds
  `(misses + prefetched) × (N + L/8)` to `other`. N is 0, 8 or 32 guest edges.
  `explicitN` prices the original LOADs at that same rate per aligned source line
  per row, merging contiguous source rows within each LOAD. This control separates
  transfer pricing from residency. Both projections keep the frame base and fixed
  memory charge and assume no extra hit latency, hint decode or overlap credit.
  Timing changes never feed back into the recorded command stream.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
