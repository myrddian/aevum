/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */
const root = document.querySelector('main')
const base = 'https://github.com/myrddian/fantasy-os/blob/8ff82c5a932857b3d7214a58256f9bf3fe5e4886/'
const template = 'https://github.com/MiSTer-devel/Template_MiSTer/blob/d6324f239f43d3b357ddcd82326e10533e32af6e/sys/emu_ports.vh'
const spec = 'spec/devices/mmio-v14.md'
const adr = 'archive/adr/0038-graphics-v2-contract.md'
const blue='#85c9ff', mint='#67e3bd', gold='#ffbf75', gray='#a6bacf', red='#ff9187'
const listings = []
function sheet(id,tab,name,desc) {
  const el=document.createElement('section')
  el.id=id
  listings.push([id,tab])
  el.innerHTML=`<div class="kicker">CONS-32 &nbsp; / &nbsp; Sheet ${String(listings.length).padStart(2,'0')} &nbsp; · &nbsp; ${tab}</div>
    <h1>${name}</h1><p class="lede">${desc}</p>`
  root.append(el)
  return el
}
const add=(el,str)=>el.insertAdjacentHTML('beforeend',str)
function refs(el,links) {
  add(el,'<div class="refs">'+links.map(([name,url])=>
    `<a href="${url.startsWith('https')?url:base+url}" target="_blank" rel="noopener">${name} ↗</a>`).join('')+'</div>')
}
function notes(el,items) {
  add(el,'<div class="notes">'+items.map(([title,body])=>
    `<div><h3>${title}</h3><p>${body}</p></div>`).join('')+'</div>')
}
function table(header,rows) {
  return '<table><thead><tr>'+header.map(s=>'<th>'+s+'</th>').join('')+'</tr></thead><tbody>'+
    rows.map(row=>'<tr>'+row.map(s=>'<td>'+s+'</td>').join('')+'</tr>').join('')+'</tbody></table>'
}
function txt(x,y,s,cls='',color='',anchor='middle') {
  return `<text x="${x}" y="${y}" class="${cls}" text-anchor="${anchor}" style="fill:${color}">${s}</text>`
}
const box=(x,y,w,h,bg,stroke='none',radius=5,extra='')=>
  `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${radius}" fill="${bg}" stroke="${stroke}" ${extra}/>`
const line=(d,c=gray,w=1.6,extra='')=>`<path d="${d}" stroke="${c}" stroke-width="${w}" fill="none" ${extra}/>`
function svg(id,h,title,body) {
  return `<svg class="drawing" xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1260 ${h}" aria-label="${title}">
    <defs><pattern id="mesh${id}" width="20" height="20" patternUnits="userSpaceOnUse">
    <circle cx="1" cy="1" r="0.82" fill="#34495b"/></pattern>
    <marker id="tip${id}" markerWidth="7" markerHeight="7" refX="6" refY="3.5" orient="auto-start-reverse">
    <path d="M0 0L7 3.5L0 7L2 3.5Z" fill="#c5d6e4"/></marker></defs>
    ${box(0,0,1260,h,'url(#mesh'+id+')')}${body}</svg>`
}
// Width annotations refer to payloads. Inspect the block for direction, control and timing.
function block([key,x,y,name,meta,kind,paths,contract,check,w=234,h=66]) {
  const mem=kind.includes('m'),future=kind.includes('p'),edge=kind.includes('e')
  const color=mem?mint:edge?gray:blue
  const bg=mem?'#113a39':edge?'#1c2a3a':'#18334d'
  const style=future?'stroke-dasharray="6 4" stroke-width="1.5"':'stroke-width="1.3"'
  return `<g class="unit" tabindex="0" role="button" aria-label="${name}" data-key="${key}" data-routes="${paths}">
    ${box(x-w/2,y-h/2,w,h,bg,future?gold:color,5,style)}
    ${txt(x,y-4,name,'name',color)}${txt(x,y+17,meta,'meta')}</g>`
}
function wire(id,[path,label,x,y,routes='',both=false,color=gray]) {
  const head=`url(#tip${id})`
  const markers=`marker-end="${head}"`+(both?` marker-start="${head}"`:'')
  return `<g class="wire" data-routes="${routes}">${line(path,'#101c29',5)}${line(path,color,1.9,markers)}
    ${label?txt(x,y,label,'pin',color):''}</g>`
}
const legend=`<div class="legend"><span><i class="blue"></i>Logic</span><span><i class="green"></i>Storage</span>
  <span><i class="future gold"></i>Proposed RTL</span><span>Bus labels in bits</span></div>`
function diagram(el,h,background,blocks,wires,paths) {
  const buttons=Object.entries(paths).map(([key,[title]])=>
    `<button data-path="${key}" aria-pressed="${key==='all'}">${title}</button>`).join('')
  const art=svg(el.id,h,el.querySelector('h1').textContent,
    background+wires.map(w=>wire(el.id,w)).join('')+blocks.map(block).join(''))
  add(el,`<div class="bar"><div class="controls">${buttons}</div>${legend}</div>
    <div class="board">${art}<div class="details" aria-live="polite"></div></div>`)
  function describe(tag,title,meaning,check) {
    el.querySelector('.details').innerHTML=`<div><div class="tag">${tag}</div><h2>${title}</h2></div>
    <p><span class="label">Behaviour</span>${meaning}</p>
    <p><span class="label">RTL review</span>${check}</p>`
  }
  function select(key) {
    el.querySelectorAll('[data-routes]').forEach(node=>{
      node.classList.toggle('dim',key!=='all' && !node.dataset.routes.split(' ').includes(key))
      node.classList.remove('chosen')
    })
    el.querySelectorAll('[data-path]').forEach(b=>b.setAttribute('aria-pressed',b.dataset.path===key))
    describe('Trace · select any block',...paths[key])
  }
  el.querySelectorAll('[data-path]').forEach(b=>b.onclick=()=>select(b.dataset.path))
  el.querySelectorAll('.unit').forEach((node,i)=>{
    node.onclick=()=>{
      const [, , ,name,meta,kind,,contract,check]=blocks[i]
      if(node.classList.contains('dim')) select('all')
      el.querySelectorAll('.chosen').forEach(n=>n.classList.remove('chosen'))
      node.classList.add('chosen')
      describe(kind.includes('p')?'Proposed RTL':'Merged design',name,contract,check)
      const detail=el.querySelector('.details')
      if(detail.getBoundingClientRect().bottom>window.innerHeight && window.innerWidth>=980)
        detail.scrollIntoView({block:'nearest'})
    }
    node.onkeydown=e=>{if(['Enter',' '].includes(e.key)){e.preventDefault();node.onclick()}}
  })
  select('all')
}
/* SPDX-FileCopyrightText: 2026 Enzo Reyes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
