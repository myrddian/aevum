/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */
const pixelSheet=sheet('pixel','Pixel processor','How one PP word reaches the band',
 'Four lanes share a program. Each lane samples with its old coordinates, then the ALU sees the new FETCH value. The arrows show dependencies. A physical implementation can take several clocks.')
diagram(pixelSheet,315,
 txt(28,26,'ONE GROUP   /   FOUR PIXELS   ·   LOGICAL WIDTHS IN BITS','tiny',gold,'start'),[
 ['issue',145,85,'Shared issue','1…16 × (32 + 32)','p','sample dst out',
  'Decode the two slots once for all four lanes. Keep a four-bit clip mask for the group.',
  'Retain word and group identity during a miss. Advance only once when the required results arrive.'],
 ['coord',461,85,'Coordinates','LIN · AFF · REG','p','sample',
  'TEX can read old register coordinates. TILE and SPR use linear or affine points.',
  'Seed signed AX and AY at 52 bits. Step groups by 8 × PA and 8 × PC. Floor negative values correctly.'],
 ['sample',799,85,'Map + input TRAM','Map 16 · texel 4 or 8','mp','sample',
  'TILE uses the entry to locate the texel. SPR derives the tile from the sprite. TEX reads a point.',
  'Measure bank conflicts and reuse. A managed miss waits for a fill even if every hint was ignored.'],
 ['select',1115,85,'FETCH result','Zero-extend to 32 / lane','p','sample dst',
  'Select the sample or the original destination byte. NOP leaves the register unchanged.',
  'Keep the returned lane index. Forward the value to a matching operand of this word without changing P.'],
 ['band',145,232,'Band memory','32 aligned · 4 enables','mp','dst out',
  'Read the band before the group runs. A later draw must see a prior committed write.',
  'Check a stalled read and a same-address dependency across draws. Keep the old word until the group finishes.'],
 ['out',461,232,'OUT gather','4 × 8 data · 4 valid','mp','dst out',
  'An active lane with P set replaces its pending byte. Disabled OUT leaves an earlier write intact.',
  'Only lane 1 writing 7 changes 0x44332211 to 0x44330711. Its byte-enable mask is 0010.'],
 ['alu',799,232,'ALU × 4','32-bit result · P per lane','p','sample dst out',
  'A compare updates P. SEL reads P. MUL16 uses unsigned low halves. REMAP needs a table byte for each lane.',
  'Measure the demand for multipliers and table ports before replication. Keep the predicate separate from the clip mask.'],
 ['regs',1115,232,'Lane state','8 × 32 + P per lane','mp','sample dst out',
  'Each group starts with zero registers and P set. FETCH writes before the ALU, including a shared destination.',
  'Account for both writes. Compare forwarding and a staged update against a multiport register file.']
],[
 ['M262 85H344','F32',303,76,'sample'],
 ['M578 85H682','Point',630,76,'sample'],
 ['M916 85H998','Index',957,76,'sample'],
 ['M1115 118V199','32',1135,159,'sample dst'],
 ['M998 232H916','R · P',957,222,'sample dst out',true],
 ['M682 232H578','8 × 4',630,222,'dst out'],
 ['M344 232H262','32 + 4',303,222,'dst out'],
 ['M205 118V173H799V199','ALU32 · active mask 4',405,166,'sample dst out',false,blue],
 ['M85 199V138H973V104H998','DST · pre-run bytes',405,131,'dst',false,mint],
 ['M1115 265V292H607V103H578','REG · old R values',846,286,'sample',false,gold]
],{
 all:['Full group','Follow the top row to FETCH, then the lower row back to the band. OUT holds the last enabled byte from each lane until the group finishes.',
 'Flux affine needed 2.65 estimated read rounds per group on one bank mapping. Test synchronous ports and forwarding first.'],
 sample:['TEX.REG paired with KEY','With lane coordinates 5 and 6 returning 7 and 0, KEY against zero leaves only the first predicate set.',
 'Delay the zero reply. Comparing the old coordinates would enable both lanes. Hold the operand dependency through the wait.'],
 dst:['DST paired with OUT','DST returns the original byte even after an earlier OUT in the group. A later enabled OUT can restore it.',
 'Keep the original value separate from the pending write. Check byte order and dependencies between draws.'],
 out:['Masked write','Only lanes inside the clipped rectangle with P set may change their pending result. Each lane contributes one byte.',
 'Exercise repeated OUT with changing predicates. Hold data and byte enables through a blocked band write.']
})
const vortexPP='https://github.com/vortexgpgpu/vortex/blob/aeb3e323e43b152e2d4a0bb490568bb2495be55e/hw/rtl/'
const gbaPP='https://github.com/MiSTer-devel/GBA_MiSTer/blob/93790a023395bbd90e5eaf4dfb2cb5910afd55f5/rtl/gba_drawer_'
const ppLink=(name,url)=>`<a target="_blank" rel="noopener" href="${url}">${name} ↗</a>`
add(pixelSheet,`<div class="scroll">${table(['Pinned RTL for study','Mechanism to inspect','CONS-32 boundary'],[
 [ppLink('GBA mode 0',gbaPP+'mode0.vhd#L175-L211')+' · '+ppLink('objects',gbaPP+'obj.vhd#L584-L626'),
  'Tile entry, flips, packed nibble and sprite offsets.','Stop at the palette index. Preserve zero and the 13-bit tile wrap.'],
 [ppLink('GBA mode 2',gbaPP+'mode2.vhd#L117-L175'),
  'Advance affine points with additions.','Keep exact 52-bit numerators. Reseed on row overrides.'],
 [source('PSX pixel pipeline',0,'rtl/gpu_pixelpipeline.vhd#L380-L429')+' · '+ppLink('Vortex fetch',vortexPP+'tex/VX_tex_fetch.sv#L78-L133'),
  'Texture tags, packed samples and request identity.','Four independent lanes can collide. Compare word steering with byte banks.'],
 [ppLink('Vortex lane',vortexPP+'core/VX_alu_int_lane.sv#L51-L80')+' · '+ppLink('multiply',vortexPP+'libs/VX_multiplier.sv#L16-L49'),
  'Shifts, logic and parameterised product width.','Use a shared decoder. Compare shared and replicated 16 × 16 products.']
])}</div>`)
refs(pixelSheet,[['PP ISA','spec/graphics/pixel-processor-v1.md'],['Group tests','tests/components/gfx2_pp_run_test.c'],
 ['Port study','archive/research/perf-log.md#what-to-take-to-rtl'],['Managed TRAM','archive/adr/0041-managed-tram.md']])
/* SPDX-FileCopyrightText: 2026 Enzo Reyes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
