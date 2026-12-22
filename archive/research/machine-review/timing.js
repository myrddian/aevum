/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */
const ddr=sheet('tram','DDR3 & TRAM','A fast bus can still leave a pixel waiting',
  'At 800 MT/s the 32-bit DDR3 interface peaks at 3.2 GB/s. The MiSTer core sees a shared 64-bit port. The wait for the first data can dominate a short transfer.')
function slider(id,label,min,max,step,value,unit) {
  return `<label class="slider">${label}<input id="${id}" type="range" min="${min}" max="${max}" step="${step}" value="${value}">
    <output for="${id}">${value} ${unit}</output></label>`
}
function value(id,unit) {
  const input=document.getElementById(id)
  input.nextElementSibling.textContent=input.value+' '+unit
  return Number(input.value)
}
add(ddr,`<div class="bar">${slider('wait','First data wait',0,1000,10,250,'ns')}
  ${slider('rate','Port clock',50,150,5,100,'MHz')}
  ${slider('lead','Head start',0,1000,10,300,'ns')}
  <button id="defaults">Reset</button></div>
  <div class="board"><div class="stats"></div><div class="figure"></div></div>`)
const stat=(label,v)=>`<div><span>${label}</span><strong>${v}</strong></div>`
function refill() {
  const wait=value('wait','ns'),mhz=value('rate','MHz'),lead=value('lead','ns')
  const beat=1000/mhz,burst=16*beat,total=wait+burst,stall=Math.max(0,total-lead)
  const span=Math.max(600,Math.ceil((total+100)/200)*200,Math.ceil((lead+100)/200)*200)
  const x=n=>236+967*n/span
  ddr.querySelector('.stats').innerHTML=stat('Port ceiling',8*mhz+' MB/s')+stat('128 B service',total.toFixed(0)+' ns')+
    stat('Serial fills',(128000/total).toFixed(1)+' MB/s')+stat('PP wait after lead',stall.toFixed(0)+' ns')
  let out=txt(28,30,'ILLUSTRATION   /   ONE COLD LINE   ·   VARIABLE FIRST RESPONSE   ·   CONTIGUOUS DATA BEATS','tiny',gold,'start')
  for(let i=0;i<=6;i++){
    const n=span*i/6
    out+=line('M'+x(n)+' 72V285','#34465a',1)+txt(x(n),61,Math.round(n)+' ns','meta')
  }
  for(const [n,label] of [[0,'Cold demand'],[1,'Early request'],[2,'Resident hit']]){
    const y=108+n*76
    out+=txt(28,y+5,label,'name',n===2?mint:blue,'start')
    if(n===2){
      out+=box(x(0),y-18,967,36,'#113b38',mint)+txt(719,y+5,'No DDR3 transaction    /    local bank and pipeline delay still apply','note',mint)
      continue
    }
    if(wait>0)out+=box(x(0),y-18,x(wait)-x(0),36,'#483728',gold,2)
    if(x(wait)-x(0)>100)out+=txt(x(wait/2),y+5,wait+' ns wait','note',gold)
    for(let j=0;j<16;j++) out+=box(x(wait+j*beat),y-18,Math.max(1,x(beat)-x(0)-1),36,'#3878a5',blue,1)
    const need=n?lead:0
    out+=line('M'+x(need)+' '+(y-25)+'v49',mint,2.5)
    if(total>need) out+=line('M'+x(need)+' '+(y+24)+'H'+x(total),red,3)
    out+=txt(x(need),y-29,'use','pin',mint)
    if(n===0)out+=txt(x(total)+8,y+5,'ready','pin',blue,'start')
  }
  out+=txt(28,323,'128 B LINE','tiny',mint,'start')+
    txt(236,323,'16 × 64-bit beats','note',blue,'start')+txt(530,323,'First data wait','note',gold,'start')+
    txt(806,323,'Exposed stall','note',red,'start')+txt(1055,323,'PP needs line','note',mint,'start')
  ddr.querySelector('.figure').innerHTML=svg('refill',346,'Single-line service illustration',out)
}
ddr.querySelectorAll('input').forEach(input=>input.oninput=refill)
document.querySelector('#defaults').onclick=()=>{
  ddr.querySelectorAll('input').forEach(i=>i.value=i.defaultValue)
  refill()
}
refill()
notes(ddr,[
 ['Bandwidth and latency','The 3.2 GB/s figure is a chip-side peak shared with Linux and the scaler. At one beat per clock the port carries 8 × MHz in MB/s. The chart adds a selected wait to 16 beats. One serialized refill delivers 128 bytes divided by that time.'],
 ['When staging helps','An early request can hide part of the wait if the right line stays resident. A managed LOAD is advisory. A dependent fetch still stalls on a miss. A local hit removes that DDR trip.'],
 ['What to measure','These inputs are hypothetical. Measure first response, gaps between beats, outstanding requests, useful bytes and starvation with Linux, upload and scanout active.']
])
add(ddr,'<div class="scroll">'+table(['Simulator · 128 B lines','Direct','Two-way LRU','Oracle capacity','Observation'],[
 ['Small scene · 31 walks','5,049,625 edges','5,040,289 edges','5,034,488 edges','Minimum within 0.115%'],
 ['Flux Tunnel · first 60 drawn frames','49,627,136 B','28,528,256 B','483,328 B','42.5% fewer fill bytes'],
 ['Flux Tunnel · mean cost','388,357.8 edges','322,423.8 edges','234,783.4 edges','37.33% above oracle']
])+'</div>')
add(ddr,'<p class="small">Minimum input/map 64/16 KiB. Oracle 512/64 KiB. The simulator charges 24 edges per fill and grants free hits. The sliders do not change these measured results.</p>')
refs(ddr,[['DE10-Nano physical interface','https://developer.analog.com/docs/hdl/user_guide/architecture/'],['DDR port',template],
 ['Latency background',adr],['Live measurements','archive/research/perf-log.md#two-way-managed-tram']])

const time=sheet('timing','Frame timing','List handoff and display flip have separate triggers',
 'A starts at zero. B is queued by 4 ms. Move the final visible write of A across a VBlank. B can start at completion even if its first write must wait for a protected display page.')
add(time,`<div class="bar">${slider('finish','A completes',5,45,0.5,22,'ms')}
  <div class="controls"><button data-end="9">Early</button><button data-end="exact">On VBlank</button>
  <button data-end="22">Late</button><button data-end="39">Two repeats</button></div>
  <span class="tag">Illustrative · 60 Hz</span></div>
  <div class="board"><div class="stats"></div><div class="figure"></div></div>`)
let exact=false
function timing(){
  const blank=1000/60,control=value('finish','ms'),end=exact?blank:control
  if(exact)time.querySelector('output').textContent='16⅔ ms'
  const idx=Math.ceil(end/blank),publish=idx*blank
  const ms=t=>t.toFixed(2)+' ms'
  const x=t=>210+1000*t/(blank*4)
  time.querySelector('.stats').innerHTML=stat('A complete',ms(end))+stat('B starts · IRQ 9',ms(end))+
    stat('A published · IRQ 10',ms(publish))+stat('Repeated blanks',idx-1)
  let img=txt(28,28,'ILLUSTRATION   /   A AND B WRITE ALTERNATING PAGES   ·   B REMAINS RUNNING THROUGH THE EXAMPLE','tiny',gold,'start')
  function segment(a,b,y,title,color){
    const width=x(b)-x(a)
    if(width<0.1)return ''
    return box(x(a),y,width,40,color+'20',color,3)+
      (width>title.length*8+12?txt(x(a)+width/2,y+25,title,'note',color):'')
  }
  const stop=4*blank
  const rows=['List slot A','List slot B','Ready result','Scanout','B target page']
  rows.forEach((label,i)=>{img+=txt(28,121+i*62,label,'name',gray,'start')})
  img+=segment(0,end,96,'Run A',blue)+segment(end,stop,96,'A free for CPU',mint)
  img+=segment(0,4,158,'Fill',gray)+segment(4,end,158,'Queued',gold)+segment(end,stop,158,'Run B',blue)
  img+=segment(0,end,220,'Empty',gray)+segment(end,publish,220,'A ready',gold)+segment(publish,stop,220,'Empty',gray)
  img+=segment(0,publish,282,'Old picture',gray)+segment(publish,stop,282,'Picture A',mint)
  img+=segment(0,publish,344,'Protected front',gold)+segment(publish,stop,344,'Writable',mint)
  for(let i=0;i<=4;i++){
    const t=blank*i,px=x(t)
    img+=line('M'+px+' 78V395',i===idx?mint:gray,1.3,'stroke-dasharray="4 4"')
    img+=txt(px,62,i?ms(t):'0 ms','pin',i===idx?mint:gray)
    if(i)img+=txt(px,416,i===idx?'IRQ 6 + 10':'IRQ 6','pin',i===idx?mint:gray)
  }
  img+=line('M'+x(end)+' 86V207',blue,3)+txt(x(end),82,'A done → B','pin',blue)
  time.querySelector('.figure').innerHTML=svg('handoff',444,'Two-slot list and display timing',img)
}
time.querySelector('input').oninput=()=>{exact=false;timing()}
time.querySelectorAll('[data-end]').forEach(b=>b.onclick=()=>{
  exact=b.dataset.end==='exact'
  time.querySelector('input').value=exact?16.5:Number(b.dataset.end)
  timing()
})
timing()
notes(time,[
 ['01   Issue and drain','END stops issue. Wait for the PP, blitter and all final writes to become visible. Save the result in a separate latch. If that latch is occupied, completion can wait. Faulted pictures never publish.'],
 ['02   Release the slot','On successful completion release A and dispatch the eligible B. Only implicit replay is paced by refresh. IRQ 9 marks a start. Producer readiness must be persistent even if no successor starts.'],
 ['03   Present once','IRQ 6 marks each VBlank. Latch a completed result, including one ready on that edge, and raise IRQ 10 even for no-flip publication. Otherwise repeat the old front. Protect both scanned and waiting pictures.']
])
add(time,'<p class="small">RTL reads COMMIT_COST, FRAME_COST and FRAME_REMAINING as zero. The simulator predicts cost. Never hold a guest clock to match a prediction. The 44.1 kHz sound frame is an unrelated event.</p>')
refs(time,[['Timing overrides',spec+'#frame-timing-profiles'],['List and page ownership',spec+'#dispatch-and-presentation'],['ADR 0038 sections 12–13',adr]])
/* SPDX-FileCopyrightText: 2026 Enzo Reyes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
