/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */
const nav=document.querySelector('nav')
nav.innerHTML=listings.map(([key,tab],i)=>`<a href="#${key}"><b>${String(i+1).padStart(2,'0')}</b>${tab}</a>`).join('')
function position(){
  return Math.max(0,listings.findIndex(([key])=>location.hash==='#'+key))
}
function showSheet(){
  const i=position()
  for(const [j,[key,tab]] of listings.entries()){
    document.getElementById(key).classList.toggle('active',i===j)
    const link=nav.children[j]
    if(i===j) {
      link.setAttribute('aria-current','page')
      if (nav.scrollWidth>nav.clientWidth) nav.scrollLeft=Math.max(0,link.offsetLeft-nav.offsetLeft-40)
      document.title='CONS-32 · '+tab
    } else link.removeAttribute('aria-current')
  }
  document.getElementById('position').textContent=(i+1)+' / '+listings.length
  window.scrollTo(0,0)
}
function go(delta){
  const id=listings[(position()+delta+listings.length)%listings.length][0]
  location.hash=id
}
document.getElementById('prev').onclick=()=>go(-1)
document.getElementById('next').onclick=()=>go(1)
document.getElementById('print').onclick=()=>window.print()
window.addEventListener('hashchange',showSheet)
window.addEventListener('keydown',e=>{
  if(e.target.matches('input')||e.altKey||e.metaKey||e.ctrlKey)return
  if(e.key==='ArrowRight')go(1)
  if(e.key==='ArrowLeft')go(-1)
})
showSheet()
/* SPDX-FileCopyrightText: 2026 Enzo Reyes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
