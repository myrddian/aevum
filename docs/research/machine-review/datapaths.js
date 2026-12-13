/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */
const cpuSheet=sheet('bus','CPU & bus','CPU address pins are always 32 bits wide',
  'Keep A[31:0] on the CPU pins and through arbitration, request latching and device selection. Only the selected device may derive a narrower local index.')
function labelledBus(y,caption,fields,color) {
  let x=226
  let s=txt(28,y+18,caption,'name',color,'start')
  for (const [name,width] of fields) {
    s+=box(x,y-10,width-4,46,'#142b3c',color,3)+txt(x+(width-4)/2,y+18,name,'note',color)
    x+=width
  }
  return s
}
const busBg=txt(28,27,'01   COMPACT SOC    /    16 MHz','tiny',blue,'start')+
  txt(875,27,'02   EXTERNAL MEMORY    /    128 MHz TARGET','tiny',mint,'start')+
  line('M28 261H1232','#415469')+
  labelledBus(289,'72 bits out →',[['Byte address A[31:0]',260],['Write data 32',260],['Lanes 4',145],['Cmd 2',145],['Wait age 2',200]],blue)+
  labelledBus(353,'37 bits back ←',[['Read data 32',520],['Ready 1',145],['Fault 1',145],['Refusal 3',200]],mint)+
  txt(28,429,'XS-DS ONLY   /   27-BIT MODULE OFFSET AFTER DECODE','tiny',gray,'start')+
  labelledBus(456,'Address fields',[['26…14   row 13',325],['13…12   BA 2',160],['11   chip 1',140],['10…1   column 10',270],['0   byte',115]],gold)+
  txt(28,516,'Two x16 beats carry one word. Row and column share pins across phases. A11 / A12 carry the write mask.','note',gray,'start')+
  line('M28 538H1232','#415469')+
  txt(28,566,'DECODE CHECK   /   SAME LOW 24 BITS, THREE DIFFERENT RESPONSES','tiny',mint,'start')+
  [['00','RAM',mint],['F0','IRQ ENABLE',blue],['01','Bus error',gold]].map(([high,label,color],i)=>{
    const x=28+407*i
    return box(x,581,390,46,'#142b3c',color)+txt(x+17,610,'0x'+high,'note',color,'start')+
      txt(x+51,610,'05A004','note',gray,'start')+txt(x+158,610,'→  '+label,'name',color,'start')
  }).join('')+
  txt(28,654,'16 MiB machine   /   A 24-bit CPU port would send all three requests to the same RAM word.','note',red,'start')
const busBlocks=[
 ['micro',145,86,'Control store','4,096 × 64 · µPC 12','m','read',
 'A synchronous read supplies the next microword. The microcode download port accepts a 12-bit address and 64-bit word.',
 'Keep fetch and execute ordering. Audit inferred RAM and read-during-write semantics.'],
 ['cpu',461,86,'CPU datapath','A[31:0] · D[31:0]','b','read dma io',
 'A two-stage microengine drives the 32-bit ALU, stacks, dispatch and instruction prefetch. Control and dispatch stores stay local.',
 'A committed DMA write invalidates conflicting prefetch. Stress back-to-back redirects and check both guest refresh age and the physical gap for each SDRAM chip.'],
 ['dma',145,202,'DMA sequencer','Compact build · ch 0','b','dma',
 'Full v12 has four channels. This compact build uses one list to control area. COPY fetches four descriptor words and advances 19-bit progress on completed writes.',
 'One held word and one address adder suffice for the transfer. Preserve STOP, errors and list ownership.'],
 ['port',461,202,'Grant + local MMIO','F005E100 · bank 0','b','dma read io',
 'Decode the compact list bank inside the CPU SoC. The selected owner alone drives the shared port. Idle cycles permit normal DMA grants.',
 'Two independently waiting lists could share this executor. Compare area, service gaps and snoop timing under contention.'],
 ['mmio',799,86,'Peripheral reply','I/O · sound · IRQ','b','io',
 'Each endpoint owns register permissions and reply data. One aggregate IRQ reaches the CPU. The compact image supports polling channel events.',
 'Verify the feature probe and unsupported register accesses. Never silently emulate an absent bank.'],
 ['fabric',799,202,'Decode + return','A32 · W32 · R32','b','read dma io',
 'Pass one selected completion, data and refusal reason. MMIO direction refusal differs from a hard bus error.',
 'Idle sidebands do not imply valid work. Track the latched request and its completion edge.'],
 ['ram',1115,86,'XS-DS pins','A13 · BA2 · DQ16','m','read dma',
 'SDRAM stores main RAM, sample bytes and the ROM backing image. Chip selection changes every 2 KiB.',
 'Constrain the forwarded clock, read return and command, data and enable launches over all corners.'],
 ['ctrl',1115,202,'SDRAM scheduler','Guest · audio · refresh','b','read dma',
 'Ordinary valid RAM access has one wait edge before READY. Internally an ACT or refresh occupies nine memory clocks.',
 'Prove the physical response before relying on the fixed guest deadline. Sheet 07 lists the measured failures.']
]
diagram(cpuSheet,676,busBg,busBlocks,[
 ['M262 86H344','64',303,78,'read'],
 ['M461 119V169','A[31:0] + D32',522,148,'read dma io',true],
 ['M262 202H344','A32 D32',303,194,'dma',true],
 ['M578 202H682','109 · A32',630,194,'read dma io',true],
 ['M799 169V119','32',819,148,'io',true],
 ['M916 202H998','32',957,194,'read dma',true],
 ['M1115 169V119','16',1136,148,'read dma',true,mint]
],{
 all:['All paths','The compact SoC exposes 86 input bits and 76 output bits. The 109 transaction bits exclude 53 bits for clocks, reset, IRQ, phase and loading.',
 'RAM_BITS = 24 describes the 16 MiB RAM window. Keep all 32 address bits on every guest transfer, including the upper byte through waits and retries.'],
 read:['RAM read','Issue a full byte address. Hold the transaction through the wait. Select the returning word only on READY.',
 'Review the late upper-halfword bypass into the CPU. Prove capture and launch timing at every clock boundary.'],
 dma:['DMA copy','The CPU bus unit grants a list request on its shared port. Four descriptor beats precede alternating reads and writes. The CPU remains the sole external bus master.',
 'CPU MOVEW wins the disk and scroll trials. For timed work check release and completion separately. In the ClockWait trace a MOVE released at 720 completed at 721.'],
 io:['MMIO','An endpoint selects its register and returns data or a refusal. A hard fault is distinct from a direction refusal.',
 'The writable IRQ 8 probe can advertise a missing SYSTEM_FEATURES register on this profile. Check kernel discovery before boot.']
})
refs(cpuSheet,[['CPU address pins','fpga/processor/cons32_processor.sv#L7-L22'],['Address map','spec/bus/memory-v9.md#address-map'],['SoC port accounting','docs/adr/0043-copy-only-fpga.md#cons32_single_soc'],['CPU implementation','fpga/processor/README.md'],['Memory controller','fpga/memory/README.md'],['Guest decoder','fpga/io/cons32_system_io.sv']])

const audio=sheet('audio','Sound','Eight PCM channels share one stepper',
 'Each voice needs independent state. The stepper can visit that state in turn, provided every prediction is ready when the next 44.1 kHz sample is captured.')
const soundBlocks=[
 ['cpu',145,81,'Sound MMIO','F005B000 · R32 / W32','b','edit',
 'A 3-bit PCM channel and 4-bit register selector address the stepper table. Guest writes precede the tick on that edge.',
 'Test a write coincident with sample capture. Both the emitted sample and next prediction must use the edited state.'],
 ['table',461,81,'8 channel records','Position 22 · frac 16','m','edit step',
 'Each row owns active and staged segments, position, fractional part, rate, volume, pan and a prediction. A consumed marker keeps reads current.',
 'The 20-bit rate feeds one predictor. Logical rows do not guarantee that Quartus inferred block RAM.'],
 ['step',799,81,'1 PCM stepper','Scan 3 · rate 20','b','edit step',
 'A spare 128 MHz slot scans one channel. Reuse position, loop and segment arithmetic across the eight records.',
 'Finish all eight predictions even during continuous guest writes. Check timing into the PCM registers.'],
 ['sample',1115,81,'Sample store','2 MiB · 19-bit word index','m','play',
 'The private region is reached over the shared SDRAM controller. The CPU cursor auto-increments and wraps. The auxiliary word payload is 32 bits.',
 'Drain pre-tick stores before frame reads. Defer later writes until the captured frame has its samples.'],
 ['synth',145,206,'8 synth voices','8 × (amp 16 + env 8)','b','play',
 'The merged RTL instantiates eight oscillator and envelope paths. Their sampled values join the PCM contributions.',
 'Measure this path independently. Stepper sharing applies to PCM. The current synth paths remain parallel.'],
 ['capture',461,206,'PCM frame latch','8 × (A21 + V8 + P8 + 4)','m','edit step play',
 'Each cached view supplies a byte address, volume, pan, play, width, filter and end IRQ. Logical visibility changes for all eight together.',
 'Preserve the write bypass and consumed state on the following guest read. Sample-end events feed IRQ 5.'],
 ['fetch',799,206,'Sample reader','8 × 16-bit mixer inputs','b','play',
 'Read each active channel at the captured address. Convert the stored format into a mixer input. Observe the tick boundary in the pending store queue.',
 'Stress sample traffic with RAM refresh and CPU reads. Verify the samples_ready deadline.'],
 ['mix',799,331,'Shared mixer','S24 × S18 → S42','b','play',
 'One multiplier serves source, volume, pan and filter operations. The dry and filter accumulators are signed 22-bit values.',
 'Keep signed shifts, rounding and saturation identical. Schedule the mixer after sample return.'],
 ['out',1115,331,'Stereo output','L16 + R16 · signed','e','play',
 'Publish the captured stereo pair one sample period later. The DAC can deliver the last captured pair after CPU HALT.',
 'Compare the exact sequence against the C reference including writes, looping, end events and final drain.']
]
const soundBg=txt(28,24,'01   STATE UPDATE    /    16 MHz GUEST + 128 MHz SCAN','tiny',blue,'start')+
  txt(28,303,'TICK INTERVAL','tiny',mint,'start')+
  txt(28,330,'362 or 363 guest clocks','name',mint,'start')+
  txt(28,352,'441 ticks per 160,000 advancing edges   ·   ≈22.68 µs per pair','meta',gray,'start')+
  txt(28,394,'SHARED SCANNER   /   EIGHT BACKGROUND VISITS BETWEEN CAPTURES   ·   SEQUENCE ONLY, NOT TO SCALE','tiny',gray,'start')+
  Array.from({length:8},(_,i)=>box(175+i*108,411,100,35,'#123933',mint)+txt(225+i*108,433,'CH '+i,'note',mint)).join('')+
  txt(28,433,'Capture n','note',blue,'start')+txt(1226,433,'Capture n+1','note',blue,'end')
diagram(audio,465,soundBg,soundBlocks,[
 ['M262 81H344','32',303,73,'edit',true],
 ['M578 81H682','Row',630,73,'edit step',true],
 ['M461 114V173','8 views',500,147,'edit step play'],
 ['M578 206H682','8×21',630,198,'play'],
 ['M916 206H1115V114','32',1016,198,'play',true,mint],
 ['M799 239V298','8×16',832,273,'play'],
 ['M145 239V269H711V298','8 voices',478,261,'play'],
 ['M916 331H998','2×16',957,323,'play']
],{
 all:['Signal flow','Standalone sound fell from 7,963 to 4,032 ALMs after PCM stepper sharing. Both fits used one DSP and excluded sample-memory service.',
 'The GF1 voice tables inspired the comparison. Earlier audio used 9,734 ALMs, 42% of that build or 23% of the FPGA.'],
 edit:['Guest write','A write changes the selected record before capture. A simultaneous tick uses the edited value. The next position read observes consumption.',
 'Exercise a register write on the tick while the background scanner is visiting another row.'],
 step:['Shared stepper','The active and staged segments remain per channel. A single stepper computes predictions in spare slots between guest accesses.',
 'The GF1 reference also walks voice tables. Compare architectures and fit boundaries before comparing voice counts.'],
 play:['Playback','The reader supplies eight PCM sources. Eight synth voices join at the shared multiplier. One signed stereo pair leaves each period.',
 'Confirm sample deadlines under refresh and queue pressure. The shared design still missed PCM register timing in its board fit.']
})
refs(audio,[['Sound design and GF1 comparison','fpga/sound/README.md#timing-and-storage'],['Stepper','fpga/sound/cons32_pcm_channels.sv'],['Mixer','fpga/sound/cons32_sound_mix.sv'],['Board fits','fpga/mister/README.md#shared-pcm-stepper-fit']])
/* SPDX-FileCopyrightText: 2026 Enzo Reyes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
