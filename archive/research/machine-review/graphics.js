/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */
const gfx=sheet('graphics','Graphics V2','Keep the pixel loop in TRAM',
 'The command processor walks a list. A pixel program works on groups of four. DDR3 carries bursts between local working storage and persistent VRAM surfaces.')
const parts=[
 ['guest',145,75,'CPU · LIBG2 / LIBGFX','A32 · W32 · R32','ep','fill pp',
 'Native LIBG2 and the frozen LIBGFX API feed the same V2 device. The CPU writes on-chip banks or pushes uploads.',
 'The board still lacks graphics. Keep the CPU DMA sequencer independent of the graphics command processor.'],
 ['bank',461,75,'Producer + renderer','A / B · 20 KiB per slot','mp','pp',
 'F0260000 selects 16 KiB of descriptors. F0264000 selects 4 KiB of commands. Validation freezes a slot before execution.',
 'Two physical lists suffice. A refused list returns to the producer without partial effects.'],
 ['cp',799,75,'CP + blitter','List 32 · U0…27 × 32','p','pp copy',
 'The CP binds surfaces and issues DRAW or DRAWD. The transfer path handles FILL, COPY, EXPAND, KEY, LINE, STORE and MOVE.',
 'LIBG2 TEXT uses CP EXPAND. Keep display text and glyph composition separate from PP work.'],
 ['prog',1115,75,'Group issue','Mask 4 · 1…16 × 64','p','pp',
 'One program word contains a 32-bit FETCH followed logically by a 32-bit ALU. Each group enables up to four adjacent pixels.',
 'A clipped group still uses the correct lane coordinates. A second array remains an experiment.'],
 ['upload',145,194,'Upload FIFO','F0270000 · 16×32','mp','fill',
 'The 64 KiB aperture accepts writes. Its architectural FIFO drains one word every two advancing edges when nonempty.',
 'Prove a downstream staging bound for DDR pauses and the page lock lifetime.'],
 ['input',461,194,'Input + map TRAM','4×16 KiB + 16 KiB','mp','fill pp copy',
 'Minimum input comprises four banks. TEX uses 4 or 8 bpp. TILE reads a 16-bit map entry and then a tile. ROWTAB can change row parameters.',
 'Measure simultaneous banks and the map-to-tile dependency. Resolve explicit scratch and managed residency within the actual RAM budget.'],
 ['fetch',799,194,'FETCH · 4 lanes','TEX · TILE · SPR · DST','p','pp',
 'A coordinate sourced from a register sees the pre-word value. DST observes the prior output pixel. A managed miss obtains bytes from VRAM.',
 'Forward the fetched result to this word’s ALU. Same-word visibility permits multiple physical stages.'],
 ['alu',1115,194,'ALU · 4 lanes','R0…R7 × 32 · P1 / lane','p','pp',
 'Each lane owns eight logical 32-bit registers, predicate P and signed 52-bit affine accumulators AX and AY.',
 'Try one row seed and incremental adds. Preserve negative rounding, clipping and predication before allocating multipliers.'],
 ['vram',145,313,'VRAM in DDR3','Surfaces · ≥16 MiB','mp','fill copy display',
 'Uploads, blits and band writes change VRAM. Coherence invalidates overlapping managed lines. Legacy scratch copies keep their old contents.',
 'Protect scanned and completed pages. The CPU cannot read this pool directly.'],
 ['refill',461,313,'Residency + transfers','128 B line · 16×64','p','fill copy',
 'Managed reads must obtain the correct data even on a miss. Optional LOADs may be dropped. Explicit scratch LOADs must copy the requested bytes.',
 'Two-way LRU is the simulator baseline. A physical design may bypass or replace if reads, ordering and ownership agree.'],
 ['store',799,313,'Band store','ENDB · visible bytes','p','copy',
 'The blitter drains each completed band into the correct VRAM rows. Transfer service also supports explicit STORE operations.',
 'Count outstanding writes through visibility. A buffered, accepted store may still block COMPLETE.'],
 ['band',1115,313,'Band buffers 0 / 1','2 × 32 KiB · 8 bpp','mp','pp copy',
 'Predicated OUT can write four one-byte indices per group. At a 1,024-pixel stride each minimum buffer holds 32 rows.',
 'Overlap store and render only where dependencies permit it. A band is neither a display page nor a command slot.'],
 ['comp',145,432,'Compositor','Front surfaces · layers','p','display',
 'Compose the published raster and scene with independent Display Copper, text, glyph and palette state. The scaler needs its own service budget.',
 'Protect scanout from arbitration delays. Repeating a front page must preserve the previous picture.'],
 ['flip',461,432,'Display selection','VBlank 6 · publish 10','p','display',
 'At VBlank consume a ready result or repeat the current front. A no-flip publication still advances the publication counter.',
 'Read the saved result even after the producer overwrites the old list. Account for page release.'],
 ['latch',799,432,'Presentation latch','6 words + stamp + valid','mp','display',
 'Store the resolved picture description separately from the two producer slots. A single occupied latch can backpressure another completion.',
 'Keep the completed result stable through the display handoff. Crossing the clock boundary requires a coherent transfer.'],
 ['done',1115,432,'Completion','END + drained writes','p','display',
 'Issue stops at END. Completion requires successful drain, page visibility and space for the result. The next eligible list may start immediately.',
 'IRQ 9 reports a start. IRQ 10 reports a publication. There is no guest IRQ dedicated to render completion.']
]
const gfxBg=txt(28,23,'CONTRACT   /   LOGICAL DATA FLOW','tiny',gold,'start')+
 txt(1230,23,'PP PROGRAM WORD   /   FETCH 32 + ALU 32','tiny',blue,'end')+
 txt(28,505,'OUT carries four 8-bit pixels at most. A lane mask suppresses writes. Physical RAM port widths remain open.','note',gray,'start')
diagram(gfx,530,gfxBg,parts,[
 ['M262 75H344','32',303,67,'pp'],['M578 75H682','32',630,67,'pp'],
 ['M916 75H998','64',957,67,'pp'],['M1115 108V130H799V161','FETCH 32',854,123,'pp'],
 ['M1115 108V161','ALU 32',1154,140,'pp'],['M145 108V161','32',166,138,'fill'],
 ['M145 227V280','32',165,258,'fill'],['M262 313H344','64',303,305,'fill copy',true,mint],
 ['M461 280V227','Fill / LOAD',510,258,'fill copy',true,mint],
 ['M578 194H682','TEX 4/8',639,186,'pp',false,mint],
 ['M916 194H998','32/lane',957,186,'pp'],
 ['M1115 227V280','4×8',1141,257,'pp',false,mint],
 ['M998 296H958V247H877V227','DST 8',927,239,'pp',false,mint],
 ['M998 313H916','Band',957,305,'copy'],
 ['M682 313H578','Rows',630,305,'copy'],
 ['M704 108V148H592V293H578','Ops',623,140,'copy',false,gold],
 ['M145 346V399','Pages',173,379,'display',false,mint],
 ['M344 432H262','Front',303,424,'display'],
 ['M799 346V374H1115V399','Visible',957,365,'display',false,gold],
 ['M998 432H916','Result',957,424,'display'],['M682 432H578','Ready',630,424,'display']
],{
 all:['All paths','The diagram shows logical transfers. The CP issues work, TRAM supplies local samples and VRAM retains the finished pages.',
 'A C loop defines observable results. Schedule the operations against real RAM ports, independent clocks and measured stall time.'],
 fill:['Managed fill','Upload the asset once. A PP request that misses in TRAM triggers a demand fill. Sample addresses always resolve to the current coherent data.',
 'Dropping every hint must leave the output unchanged. Never drop an explicit scratch LOAD.'],
 pp:['Pixel group','A word dispatches FETCH and ALU operations. The latter sees the newly fetched operand. Masked OUT writes only active pixels.',
 'Verify per-lane results, hazards, DST and row overrides. A logical slot is not a single-cycle combinational requirement.'],
 copy:['Band store','ENDB stores visible rows through the transfer service. A second band can proceed when storage and order permit.',
 'Protect each local buffer through its final read. Prove global visibility before completion.'],
 display:['Publication','After successful drain, save page selection and fence. VBlank consumes the saved result. Dispatch runs independently.',
 'The list controller can reuse a slot while the display waits. A new write may stall on a protected page.']
})
add(gfx,'<p class="small"><a href="#pixel">Trace one PP word and compare reference circuits →</a></p>')
refs(gfx,[['List ISA','spec/graphics/command-list-v1.md'],['Pixel ISA','spec/graphics/pixel-processor-v1.md'],['Managed views','archive/adr/0041-managed-tram.md'],['Upload contract','spec/devices/mmio-v14-upload.md'],['Bus map','spec/bus/memory-v9.md']])
/* SPDX-FileCopyrightText: 2026 Enzo Reyes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
