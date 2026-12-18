/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */
const system=sheet('machine','System map','One machine, two memory pools',
  'Keep guest memory predictable. Use DDR3 bursts for graphics and serve active pixels from local TRAM.')
const units=[
 ['host',145,76,'MiSTer loader','File offset 27 · D16','e','boot',
 'A sequential WIDE file stream programs the microcode store. Native and ROM loaders write through the SDRAM controller during reset.',
 'Gate execution on initialization and a valid image. Preserve the 27-bit file offset until validation.'],
 ['cpu',461,76,'CONS-32 CPU','16 MHz · A[31:0] · D32','b','boot ram io upload sound draw',
 'All 32 CPU address lines are mandatory. RAM size changes the RAM limit only. The upper byte selects high MMIO and ROM regions together with the remaining bits.',
 'Keep control store latency, refusal codes, prefetch invalidation and fault boundaries observable.'],
 ['slots',799,76,'List slots A / B','2 × (16 + 4 KiB)','mp','draw',
 'Each slot holds 256 × 16 descriptor words plus 1,024 command words. The producer writes the free slot and COMMIT freezes it for validation.',
 'Release a slot on completion. Snapshot padding and copying do not imply a third physical bank.'],
 ['cp',1115,76,'Command processor','32-bit list words','p','draw',
 'Decode lists in order. The CP issues pixel programs and owns blits, fills, transfers and band stores. The CPU’s DMA sequencer runs independently.',
 'Share decoding and address generation where possible. Count unfinished writes before declaring completion.'],
 ['dma',145,187,'DMA sequencer','A[31:0] · D32','b','ram',
 'The CPU arms timed work early. The sequencer delivers the event without waiting for software to reach the right instruction. Compact MiSTer needs the ClockWait option.',
 'Check the promised event edge under CPU contention. Full v12 allows one timed sound reservation even with four list channels.'],
 ['port',461,187,'Bus owner','A[31:0] · 72 out / 37 in','b','ram io upload sound draw',
 'CPU and sequencer share one downstream bus. Request includes byte address, data, command, wait age and byte enables.',
 'Keep the owner stable through waits. A DMA store becomes visible to CPU prefetch on successful completion.'],
 ['input',799,187,'Input + map TRAM','64 + 16 KiB minimum','mp','draw',
 'Resident bytes feed the PP locally. A managed miss requests VRAM data. Explicit scratch keeps the copied contents.',
 'Budget simultaneous reads, tags, refill writes, scratch and bank conflicts. Test a dependent TILE lookup.'],
 ['pp',1115,187,'Pixel processor','4 lanes · FETCH + ALU','p','draw',
 'One array runs straight-line 64-bit words over four adjacent pixels. A lane observes its own FETCH in the same word.',
 'Schedule and forward data across stages. Logical width does not fix physical port count.'],
 ['io',145,298,'System I/O','FIFO · disk · timers · text','b','io',
 'Input events are 32 bits. Disk sectors use a 16-bit buffer port and 32-bit LBA. The system has two timers and a text store.',
 'No pixel scanout from the text store yet. Route device events to the interrupt controller.'],
 ['decode',461,298,'Address decode','A[31:0] · W32 · R32','b','ram io upload sound draw',
 'Decode the full byte address, then select one reply. The V2 branch to the right is a proposed addition. The compact port consumes its MMIO locally.',
 'Check SYSTEM_FEATURES discovery. An unsupported device must not appear through an unrelated writable IRQ bit.'],
 ['push',799,298,'Upload window','64 KiB · FIFO 16 × 32','mp','upload',
 'A write-only aperture pushes words to the selected VRAM destination. This window is never a RAM backing store.',
 'Preserve drain timing and page locks. Size physical staging from measured DDR service gaps.'],
 ['output',1115,298,'Output TRAM','2 × 32 KiB minimum','mp','draw',
 'Two local buffers hold 8-bit band pixels. DST reads the old pixel. ENDB stores visible row bytes to the designated VRAM surface.',
 'Prevent premature reuse while a store is outstanding. These are independent of list slots and display pages.'],
 ['sound',145,409,'Audio engine','8 PCM + 8 synth','b','sound',
 'PCM uses a shared stepper and the auxiliary SDRAM port. Synth and PCM sources share the mixer.',
 'The audio frame pulse means one sample tick. Never connect it to a graphics frame event.'],
 ['ctrl',461,409,'SDRAM controller','128 MHz target · CL3','b','ram sound',
 'Schedule guest requests, sample fetches, refresh and reset loading. The guest clock is divided by eight.',
 'External timing failed the last board fit. Review capture, write launch, command pins and clock constraints.'],
 ['bridge',799,409,'DDR burst service','Word addr 29 · D64 · BE8','p','upload draw display',
 'Proposed arbitration for uploads, CP transfers, managed fills, band stores and composition. The MiSTer DDR port is currently tied off.',
 'Separate request acceptance, returned data and write visibility. Bound interference and instrument starvation.'],
 ['vram',1115,409,'DDR3 · VRAM','32 DQ · ≥16 MiB VRAM','mp','upload draw display',
 'The HPS controller shares physical DDR3 with Linux and the scaler. The 32-bit external bus differs from the 64-bit interface presented to the FPGA.',
 'No CPU memory mapping. Measure tails and sustained service under concurrent display and host traffic.'],
 ['dac',145,520,'Stereo output','2 × S16 · 44.1 kHz','e','sound',
 'The mixer publishes signed left and right samples one sample period after capture.',
 'Check the final sample after HALT. CPU time and output delivery have different stop rules.'],
 ['ram',461,520,'XS-DS SDRAM','128 MiB module · x16','m','ram sound',
 'The default board design gives the CPU 16 MiB of RAM, sound 2 MiB of private sample memory, and a 128 KiB ROM window.',
 'Two chips share DQ. Row A13, bank BA2 and a chip select identify a physical location over multiple phases.'],
 ['comp',799,520,'Compositor','Pages · glyphs · Copper','p','display',
 'Combine published raster and scene pages with palette, text, glyph and per-row state. Feed the scaler through a finished surface.',
 'Schedule scanout service independently of PP issue. Prove the picture stays stable on a repeated refresh.'],
 ['video',1115,520,'Display / scaler','RGB24/32 · scaler FB','ep','display',
 'The target consumes a completed result at VBlank. The merged wrapper only generates a blank raster for the MiSTer menu.',
 'Keep IRQ 9 for dispatch and IRQ 10 for publication. Measure physical display timing independently.']
]
const net=[
 ['M262 76H344','16',303,68,'boot'],
 ['M461 109V154','A[31:0] + D32',522,136,'ram io upload sound draw'],
 ['M262 187H344','A32 D32',303,179,'ram',true],
 ['M461 220V265','109 incl. A32',522,246,'ram io upload sound draw',true],
 ['M344 298H262','32',303,290,'io',true],
 ['M461 331V376','32',480,358,'ram',true],
 ['M344 320H305V386H262','32',285,357,'sound',true],
 ['M262 423H344','32',303,415,'sound',true],
 ['M145 442V487','2×16',173,469,'sound'],
 ['M461 442V487','16',480,469,'ram sound',true,mint],
 ['M578 298H682','32',654,290,'upload',false,gold],
 ['M578 282H619V76H682','32',650,68,'draw',false,gold],
 ['M916 76H998','32',957,68,'draw',false,gold],
 ['M1115 109V154','64',1135,136,'draw',false,gold],
 ['M916 187H998','4/8 bpp',958,179,'draw',false,mint],
 ['M1115 220V265','4×8',1141,247,'draw',true,mint],
 ['M799 331V376','32',820,358,'upload',false,gold],
 ['M1115 331V354H880V376','Store',1020,347,'draw',false,gold],
 ['M916 392H954V205H916','Fill',954,285,'draw',false,mint],
 ['M916 421H998','64',957,413,'upload draw display',true,gold],
 ['M799 442V487','64',819,469,'display',true,gold],
 ['M916 520H998','24/32',957,512,'display',false,gold]
]
const bg=txt(28,24,'01   GUEST DOMAIN    /    IMPLEMENTED RTL','tiny',blue,'start')+
  txt(650,24,'02   GRAPHICS V2    /    PROPOSED BOARD PATH','tiny',gold,'start')+
  line('M630 36V568','#475467',1,'stroke-dasharray="2 6"')+
  txt(28,576,'CPU ADDRESS   /   ALL 32 LINES THROUGH DECODE','tiny',mint,'start')+
  txt(650,576,'No direct CPU → VRAM reads   ·   Widths denote payloads','tiny',gray,'start')
diagram(system,594,bg,units,net,{
 all:['All paths','The sequencer handles timed work. Full v12 has four channels. Compact MiSTer has one, with optional clock waits. Two lists sharing one executor are under study.',
 'Preserve A[31:0] at CPU pins and through arbitration. Truncating to 24 bits maps IRQ ENABLE at 0xF005A004 onto RAM at 0x0005A004.'],
 boot:['Boot','The microcode loader assembles a 64-bit control word from 16-bit host data. The processor waits for valid loading and SDRAM initialization.',
 'Native and ROM installations take a separate path into the RAM controller under reset. The highlighted path is microcode only.'],
 io:['I/O','The address decoder selects disk, timers, text or input. The device drives the chosen response. Its own state stays local.',
 'The disk uses a 32-bit LBA and 16-bit buffer data. Keep sector transfers distinct from the CPU byte lane mask.'],
 ram:['CPU / DMA','Arm timed actions ahead of their deadline. In full v12, a timed sound MOVE can target the sample that hears the change. The compact option uses CPU edges only.','Test a busy CPU and a late arm. A generic WAIT gives MOVE priority only. A timed MOVE reserves service.'],
 sound:['Sound','The CPU changes audio state over MMIO. A separate word port serves samples in the SDRAM pool.','Eight PCM channels share one stepper. Inspect sheet 03 for the sample deadline.'],
 upload:['Upload','The CPU writes a word into the upload FIFO. Physical staging packs bursts for DDR3.','The logical FIFO drains independently of burst service. Track the visibility of each accepted write.'],
 draw:['Render','The processor fills a slot. The CP issues DRAW. Local TRAM supplies samples and collects the band. The blitter stores it to VRAM.','Trace data hazards through completion. The PP can stall on a miss while unrelated resident work remains local.'],
 display:['Display','Composition reads the published surfaces. The selected front pages stay protected until released at a display boundary.','Check a late render. The current picture repeats and the next list can dispatch independently.']
})
refs(system,[['Sequencer timing','spec/devices/mmio-v12.md#wait-and-timing'],['Compact profile','archive/adr/0043-copy-only-fpga.md'],['Board top','fpga/mister/cons32_machine.sv'],['MiSTer port widths',template],['V2 contract',adr],['Graphics implementation map','archive/research/graphics-v2-rtl-map.md']])
/* SPDX-FileCopyrightText: 2026 Enzo Reyes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
