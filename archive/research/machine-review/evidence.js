/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */
const fit=sheet('fit','Board fit','The board deadline is at the pins',
 'Quartus Lite 23.1std.1 · 5CSEBA6U23I7. The compact SoC meets 16 MHz in isolation. The earlier COPY/END board image failed 128 MHz SDRAM timing. The current compact board fit is still open.')
function stage(x,y,top,sub,color,w=222) {
  return box(x-w/2,y-30,w,60,'#142a39',color)+txt(x,y-4,top,'name',color)+txt(x,y+17,sub,'meta')
}
const timingSketch=txt(26,27,'READ RETURN   /   LATEST HIGH HALFWORD CAN REACH GUEST LOGIC DIRECTLY','tiny',red,'start')+
  txt(26,160,'CANDIDATE   /   PLACE A TIMING BOUNDARY AT THE MEMORY INTERFACE','tiny',mint,'start')+
  line('M150 83H1110',red,2)+line('M150 218H1110',mint,2)+
  stage(146,83,'DQ pins','16 bits · CL3',gray)+stage(464,83,'Live bypass','high 16 + saved low 16',red)+
  stage(792,83,'Reply mux','RAM or selected device',red)+stage(1110,83,'Guest logic','CPU or list owner',blue)+
  stage(146,218,'DQ pins','16 bits · CL3',gray)+stage(464,218,'Capture register','16 bits per beat',mint)+
  stage(792,218,'Word assembly','32 bits · response valid',mint)+stage(1110,218,'Guest reply','prove READY edge',blue)+
  [83,218].map(y=>[305,628,951].map((x,i)=>txt(x,y-9,['16 →','32 →','32 →'][i],'pin')).join('')).join('')+
  txt(30,282,'8 × 7.8125 ns = 62.5 ns per guest clock. A nine-clock ACT reservation can span the edge. Prove the phase schedule.','note',gray,'start')
function meter(label,used,capacity,color){
  const pct=used*100/capacity
  return `<div class="row"><strong>${label}</strong><b>${used.toLocaleString('en-US')} / ${capacity.toLocaleString('en-US')} · ${pct.toFixed(1)}%</b></div>
    <div class="meter"><i style="width:${pct}%;background:${color}"></i><i style="flex:1;background:#294052"></i></div>`
}
add(fit,`<div class="board" style="margin-top:18px">${svg('read',305,'Memory capture options',timingSketch)}</div>
  <div class="columns"><div class="panel"><div class="kicker">Earlier COPY/END board · fast fit</div>
  <h2>Whole board before Graphics V2</h2>
  ${meter('ALMs placed',22477,41910,blue)}${meter('M10K blocks',93,553,mint)}${meter('DSP blocks',36,112,gold)}
  <p>Quartus estimated 19,203 ALMs needed. Placement used 22,477. Neither figure includes Graphics V2. The old four-channel engine alone accounted for about 14,758 ALMs in its own board build.</p>
  </div><div class="panel"><div class="kicker">Same image · worst slack in ns</div><h2>External timing failed</h2>
  ${table(['Pin group','Setup','Hold'],[
    ['Read DQ','<span class="red">−34.648</span>','+1.774'],
    ['Write DQ','<span class="red">−17.298</span>','<span class="red">−0.172</span>'],
    ['Address / bank / command','<span class="red">−30.036</span>','<span class="red">−0.937</span>']
  ])}
  <p>Constrain both directions and review the actual failing endpoints. Capturing read data alone cannot repair command and write launches. A generated bitstream does not establish closure.</p></div></div>`)
notes(fit,[
 ['Compact SoC · separate fit','CPU direct 4,574 placed ALMs. Compact 5,162, a 588 ALM increase. Optional clock waits raise the total to 5,426. Rerun the full board before allocating the remaining logic.'],
 ['Local storage · lower bound','Minimum TRAM needs 64 + 16 + 2 × 32 KiB. Two list slots add 40 KiB. Those 184 KiB alone require at least 148 M10Ks if packed ideally. Add tags, display memories, buffers and port replication separately.'],
 ['Open software boundary','The compact path polls events. IRQ enable bit 8 can read back even though SYSTEM_FEATURES is absent. The kernel expects four banks. Resolve discovery and prove a real kernel boot.']
])
refs(fit,[['Board report','fpga/mister/README.md#earlier-copyend-image'],['Compact fit','fpga/mister/sequencer-area.md'],['Read bypass','fpga/memory/cons32_sdram.sv#L54-L60'],['IRQ probe','kernel/seq_jobs.c#L16-L26'],['Clock constraints','fpga/mister/cons32.sdc']])

const reuse=sheet('cores','MiSTer cores','Start from a proven circuit pattern',
 'Inspect the pinned module and its caller. Separate the mechanism worth testing from the guest behaviour that belongs to the other machine. This review imports no RTL.')
const repos=[
 'PSX_MiSTer/blob/94c0dec69e6c062b0790851d1ea0e68974f80726/',
 'ao486_MiSTer/blob/3f9d5095426c75abe9d0a0b9609b0d45c1d148c8/',
 'Saturn_MiSTer/blob/964714a0655ca10321c735da2dfb7d828d9966e0/',
 'Minimig-AGA_MiSTer/blob/6488549b9d416e9ad18f5b485455cb59d1c94319/',
 'Template_MiSTer/blob/d6324f239f43d3b357ddcd82326e10533e32af6e/'
]
const up=(id,file)=>'https://github.com/MiSTer-devel/'+repos[id]+file
const source=(label,id,file)=>`<a target="_blank" rel="noopener" href="${up(id,file)}">${label} ↗</a>`
const voice=txt(24,28,'GRAVIS ULTRASOUND   /   GF1 TABLES','tiny',mint,'start')+
 txt(659,28,'CONS-32   /   ONE PREDICTOR, EIGHT INDEPENDENT RECORDS','tiny',blue,'start')+
 line('M628 20V217','#365267')+
 stage(125,117,'Voice index','5 bits · 32 voices',blue,188)+
 stage(423,78,'Voice RAM 1','32 × 128 bits',mint,255)+stage(423,161,'Voice RAM 2','32 × 20 bits',mint,255)+
 line('M219 117H254V78H295M254 117V161H295',mint,2)+txt(253,108,'5','pin')+
 stage(776,117,'Channel index','3 bits · 8 channels',blue,219)+
 stage(1100,78,'State + prediction','Guest edit or scan',mint,245)+
 stage(1100,161,'Shared arithmetic','Loop · rate · position',blue,245)+
 line('M886 117H928V78H977M1100 108V131M978 161H928V117',blue,2)+
 txt(927,108,'3','pin')+txt(950,154,'←','pin')+
 txt(26,221,'Independent state records preserve software-visible concurrency. Arithmetic can be shared if each deadline is met.','note',gray,'start')
add(reuse,`<div class="board" style="margin-top:18px">${svg('voices',241,'GF1 and CONS-32 voice organization',voice)}</div>
 <div class="scroll">${table(['Pinned reference','Mechanism to inspect','Decision for CONS-32','Source terms observed'],[
  [source('PSX SDRAM',0,'rtl/sdram.sv#L228-L301'),'Capture DQ in a register and assemble client words in later phases.',
  '<strong>First comparison.</strong> Adapt the capture schedule to x16 XS-DS wiring and 128/16 MHz. PSX uses about 100/33 MHz. Test late READY and refresh.','File GPL-3.0-or-later'],
  [source('Minimig SDRAM',3,'rtl/sdram_ctrl.v#L216-L235'),'Schedule a chipset slot and forward registered data.',
  'Compare registered return timing and write forwarding against the PSX approach. Keep our wait and cancellation rules.','File GPL-3.0-or-later'],
  [source('Template DDR service',4,'sys/ddr_svc.sv#L52-L106'),'Two read clients share a 64-bit return port and an 8-bit burst count.',
  '<strong>Try in a read-only fixture.</strong> Request 16 beats, vary wait and return gaps, and check priority starvation. No upload or store path here.','File GPL-3.0-or-later'],
  [source('PSX DDR',0,'rtl/ddram.sv#L83-L236'),'Multiplex five clients and handle returned beats.',
  'Study request ownership. Replace the PSX memory base and short one/two-beat policy. Prove 16-beat fills and write visibility.','File GPL-3.0-or-later'],
  [source('ao486 L2',1,'rtl/cache/l2_cache.v#L48-L72'),'Four ways with tags, dirty state and LRU.',
  'Use as a tag-RAM comparison. Managed TRAM has two read-only ways in simulation. Drop CPU writeback and PC memory decoding.','RTL tree · BSD 2-clause'],
  [source('ao486 GF1',1,'rtl/soc/gus/gf1.v#L2657-L2672'),'Two voice RAMs share an index. The isolated fit used 1,141 ALMs, 8 M10Ks and one DSP.',
  'Reference for table walking. Keep the CONS-32 staged segments, bypass and 44.1 kHz contract. Compare like-for-like controller scope.','RTL tree · BSD 2-clause'],
  [source('Saturn SCSP',2,'rtl/Saturn/SCSP/SCSP.sv#L285-L329'),'Carry a 5-bit slot number through shared stages.',
  'Study identity and dependency tracking for shared units. Keep as a design reference until terms are verified.','Terms unverified']
 ])}</div>`)
add(reuse,'<p class="small">File notices apply to the named sources. Review dependency terms, upstream revision and attribution in the provenance record before any import. Keep the pinned MiSTer framework unchanged.</p>')
refs(reuse,[['ao486 license',up(1,'LICENSE')],['Sound fit comparison','fpga/sound/README.md'],['Provenance policy','docs/provenance/sources.md'],['FPGA guidance','fpga/AGENTS.md']])
/* SPDX-FileCopyrightText: 2026 Enzo Reyes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
