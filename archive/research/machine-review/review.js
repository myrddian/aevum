/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */
const brief=sheet('brief','RTL brief','Draw the schedule before choosing the circuit',
 'Use the contract for externally visible behaviour and the C model for test vectors. For each independent state record, show which physical operator serves it and when the result must be visible.')
const schedule=txt(28,30,'CLOCK RELATIONSHIPS   /   CURRENT BOARD TARGETS   ·   CONTROL EVENTS ARE NOT INTERCHANGEABLE','tiny',gray,'start')+
  txt(28,84,'SDRAM 128 MHz','name',blue,'start')+
  txt(28,151,'Guest 16 MHz','name',mint,'start')+
  Array.from({length:8},(_,i)=>{
    const x=232+i*122
    return line('M'+x+' 54V182','#344a5d',1,'stroke-dasharray="4 4"')+
      line('M'+x+' 94v-32h61v32h61',blue,2)+txt(x+61,116,String(i+1),'meta')
  }).join('')+line('M1208 54V182','#344a5d')+line('M232 163v-32h488v32h488v-32',mint,2)+
  txt(720,192,'One guest period · 62.5 ns · issue and return phases must be specified separately','note',gray)+
  txt(28,239,'Other events','name',gold,'start')+
  txt(232,239,'Audio 44.1 kHz   /   Guest VBlank 60 Hz   /   OSD raster ≈60.95 Hz   /   DDR port clock TBD','note',gold,'start')
add(brief,`<div class="board" style="margin-top:18px">${svg('clocks',264,'Eight memory cycles per guest period',schedule)}</div>
  <div class="columns"><div class="panel"><div class="kicker">Before writing a module</div>
    <h2>Attach these five items to the review</h2>
    <ol><li>Name the profile, architectural owner, consumer and first observable effect. Cite the amended contract.</li>
    <li>Keep CPU A[31:0] through decode. Show request, grant, response, held state, clock and reset. Reject a 24-bit CPU address port even with 16 MiB RAM.</li>
    <li>Schedule a normal transaction and a worst case. Include port collisions, refresh, backpressure and interrupted work.</li>
    <li>Compare a pinned MiSTer block. Budget logic, RAM ports and copies, DSPs and clock slack. Explain each parallel operator with a deadline.</li>
    <li>Test 0x0005A004, 0xF005A004 and 0x0105A004 on the 16 MiB profile. Verify RAM, IRQ ENABLE and bus error respectively, with no aliasing.</li></ol>
  </div><div class="panel"><div class="kicker">Before accepting an implementation</div>
    <h2>Keep evidence separated</h2>
    ${table(['Proof','What it establishes'],[
      ['C model','Results and order. Synthetic cost and replay state stay in software.'],
      ['RTL simulation','Guest edges where fixed, visibility, handshakes, faults and progress under stalls.'],
      ['Standalone fit','Operator sharing, RAM inference and local paths at a named part, clock and seed.'],
      ['Complete fit','Real fanout, packing, pin delays and setup/hold slack across corners.'],
      ['Board run','Boot and discovery, audio continuity, DDR tail latency, display underflow and publication cadence.']
    ])}
  </div></div>`)
notes(brief,[
 ['First · guest memory','Compare registered read capture with the existing bypass. Include masked writes, command launch and refresh. A new register must still meet the defined guest edge.'],
 ['Next · independent devices','Check the compact discovery probe. Trace a sound edit on a sample tick and CPU prefetch across a DMA store. Resolve the physical display and guest VBlank relationship.'],
 ['Then · one PP','Exercise one array with actual local RAM ports, a managed miss and band writeback. Measure bandwidth under simultaneous uploads and display before considering another array.']
])
refs(brief,[['FPGA rules','fpga/AGENTS.md'],['Contract and verification','docs/fpga-and-verification.md'],['Graphics V2 amendments',adr],['Compact list profile','archive/adr/0043-copy-only-fpga.md']])
/* SPDX-FileCopyrightText: 2026 Enzo Reyes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
