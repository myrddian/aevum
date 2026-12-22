<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact band output pipeline

The [band contract](compact-v2-band-writes.md#3-internal-bus-contract)
and [ADR 0058](../adr/0058-compact-band-output.md) still apply. ENDB
exports the visible bytes in each row, then releases the band after the
final write reply. No guest command, sideband or board pin changes.

Use the rising edge of the 64 MHz graphics clock. Synchronous reset
discards all requests, queued words and pending replies. The CP owns
bank selection and submits the existing six words. The blitter owns
addressing, masks, the four-word FIFO, row carry and completion.
Scratch arbitrates its one read and one write port. Its band RAM can
service a next read while the previous read returns. A PP write to
the other bank may proceed on the same edge. The fabric still owns
protection and the single outstanding DDR transaction.

| Boundary | Bits | Contract |
| --- | ---: | --- |
| CP to blitter | 45 | Valid, two-bit op and 42-bit payload, accepted on ready |
| Blitter to CP | 3 | Ready, done, fault |
| Blitter to scratch | 53 | Valid, two-bit space, 14-bit word index, four zero enables and 32 unused data bits |
| Scratch to blitter | 35 | Ready, done, fault, 32-bit data valid on successful done |
| Blitter to fabric | 94 | Valid, 21-bit beat index, eight enables and 64-bit packed data |
| Fabric to blitter | 4 | Take, give, last, fault. Last acknowledges one write |
| Read bus to blitter | 64 | Unchanged, unused for band export |

With clock and reset the blitter retains 150 input and 150 output bits.
The FIFO and 24-bit carry are private. The scratch change affects only
read grants. It adds no ports. Each requester holds valid and payload
until acceptance. A read takes one FIFO credit at acceptance. Reuse the
read port on the previous successful reply. A write frees two FIFO
positions on take and awaits last before offering another write. Row
padding never crosses to the next row. A fault stops new offers, drains
any offers already held and outstanding replies and reports one terminal
failure. No verification reads are generated.

For an aligned row, request word 0 on edge 0. On edge 1 accept word 1
as word 0 returns. Edge 2 returns word 1 and accepts word 2. Edge 3
offers the first packed beat, receives word 2 and requests word 3.
If DDR blocks the offer, word 3 may still return into the last reserved
position. Further reads stop until the fabric accepts the beat. With no
stalls the fabric acknowledges on edge 4 and the second beat can
transfer on edge 5. The final reply still gates completion.

## RTL measurements

The [integrated test](../../fpga/test/compact/packed_write_test.sv)
preloads both banks and exports ten consecutive bands (nine 51-row
bands and the last 21 rows). The comparison uses the same harness on
50e and on 50e with only the blitter and scratch grant changes. It
omits the new contention case and cadence assertions on both builds
to allow the older implementation to run. Counts include all sixty
packet words. The independent PP and display paths are idle here.

| 640×480 export | 50e clocks | Pipelined clocks | Pipelined time at 64 MHz |
| --- | ---: | ---: | ---: |
| No injected waits | 230,960 | 78,800 | 1.231 ms |
| DDR busy for 2/7 and protection blocked for 1/11 clocks | 268,873 | 100,721 | 1.574 ms |

Both versions read 76,800 scratch words and issued 38,400 packed writes
without reading DDR. With no stalls, the new regression checks all 159
successive word intervals and 79 beat intervals within every row.
Adding the competing PP reads shifts the phase of injected stalls and
gives 100,687 clocks on the full test. A pending PP destination read can
win arbitration on the edge that a prior copy read returns. Otherwise
a continuous row of copies could block the PP until the next row.

The [fault regression](../../fpga/test/compact/band_pipeline_test.sv)
also checks a full queue at reset, delayed reads and writes, stable
offers during independent faults and a fault on either final reply.
These are RTL results. A list with concurrent rendering can hide some
of the export time, so the speedup of this isolated test does not
predict the change in application frame time.
