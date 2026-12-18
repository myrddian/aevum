/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */
const drain=sheet('barrier','Write visibility','What can we borrow from Minimig RTG?',
 'Minimig separates the last blitter request from completion. Its DDR controller acknowledges a barrier after draining pending work and clearing cache state. That separation is useful for V2.')
const barrierStages=[
 [145,'RTG blitter','Captured descriptor','Issue ends','List END · no new work'],
 [462,'End barrier','Request 1 →','Outstanding work','PP · blitter · stores'],
 [799,'DDR controller','Drain · clear · ACK 1','Visible writes','Readers see final data'],
 [1115,'Finish','Busy 0 · done 1','Ready result','Latch space · success']
]
function processRow(y,ref){
  const color=ref?blue:gold
  const body=barrierStages.map(([x,t1,s1,t2,s2])=>stage(x,y,ref?t1:t2,ref?s1:s2,color,230)).join('')
  const arrows=[260,577,914].map((x,i)=>wire('barrier',[
    'M'+x+' '+y+'H'+(barrierStages[i+1][0]-115),'',0,0,'',false,color])).join('')
  return body+arrows
}
const steps=txt(30,30,'MINIMIG RTG   /   OPERATION ORDER   ·   ACK RETURNS TO THE BLITTER','tiny',blue,'start')+
 processRow(87,true)+txt(30,163,'CONS-32   /   REQUIRED OUTCOMES   ·   PHYSICAL FENCE PROTOCOL OPEN','tiny',gold,'start')+
 processRow(220,false)+
 txt(30,302,'V2   /   A VBLANK MAY OCCUR WHILE WRITES ARE STILL PENDING','tiny',mint,'start')+
 line('M80 356H1170',gray,2)+
 [[99,'Last store','Accepted',blue],[349,'VBlank','Keep old front',gold],[620,'Visible','Drain succeeds',mint],
  [861,'Complete','Release slot',mint],[1115,'VBlank','Publish',blue]].map(([x,a,b,c])=>
  box(x-6,350,12,12,c,c,6)+txt(x,340,a,'note',c)+txt(x,387,b,'meta')).join('')+
 txt(30,428,'Example with space in the latch. Completion can coincide with visibility or VBlank. Preserve the defined same-edge order.','meta',gray,'start')
add(drain,`<div class="board" style="margin-top:18px">${svg('barrier',452,'Minimig and proposed V2 completion comparison',steps)}</div>
<div class="scroll">${table(['Source boundary','What is there','What the V2 design must establish'],[
  [source('RTG blitter',3,'rtl/rtg_blit.v#L1154-L1168'),'29-bit word address, 64-bit data, 8-bit enables and burst count. Separate request / ACK. A 2,048 × 64-bit local row store.',
   'Reuse the separation of issue and completion. Size our own band memories. The blitter file lacks a clear local license notice, so keep it reference-only.'],
  [source('DDR controller',3,'rtl/ddram_ctrl.v#L478-L517'),'The controller waits for empty queues and no active transfer, then requests a cache clear. The file declares GPL-3.0-or-later.',
   'Specify the visibility guarantee at each reader. A full flush on every band would sacrifice cross-band reuse. Invalidate affected managed lines and preserve scratch.'],
  [source('Scaler base',3,'rtl/rtg.v#L37-L40'),'A high-word latch and a low-word write publish a complete 32-bit base. The file declares GPL-3.0-or-later.',
   'Use an atomic handoff for pages, flip mask and stamp. Keep the V2 VBlank rule. Per-row palette effects require an RGB24 or RGB32 composition target.']
])}</div>`)
add(drain,'<p class="small">Candidate test · Hold the last store in a queue across VBlank. Check the old picture, then release the write and verify the next eligible publication. Repeat with a fault and with the presentation latch full.</p>')
refs(drain,[['V2 completion',spec+'#frame-timing-profiles'],['Output and display contract',adr],['RTG row memory',up(3,'rtl/rtg_blit.v#L129-L152')]])
/* SPDX-FileCopyrightText: 2026 Enzo Reyes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
