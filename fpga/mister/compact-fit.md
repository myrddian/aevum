<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact V2 board placement, run 38c

Quartus Prime Lite 23.1std.1, Cyclone V 5CSEBA6U23I7, physical `sys_top`,
fast fit, MiSTer framebuffer enabled. The build used the PP acceptance
statements inline. In the repository those same statements are in
`accept_issue`. The staged source comparison matched after inlining that
task and stripping comments and whitespace. The 4 KiB font matched exactly.

**Placement passed. Timing failed.** The assembler emitted an RBF. The
board check verified all 145 assigned pins and zero virtual pins. No
physical boot was attempted. Do not treat these figures as timing closure.

Quartus reports 28,758 ALMs needed (69%) after estimating packing. Physical
placement occupies 31,972 (76%). Use the placed number for the conservative
budget. Registers share ALMs with logic. The register margin is nominal.
Fractional allocations and the small residual reflect hierarchy rounding.
Child tables break down a parent. Add only the rows in the board breakdown.

| Component | Placed ALMs | ALMs needed | Registers | M10K | DSP |
|---|---:|---:|---:|---:|---:|
| Used | 31,972 | 28,758 | 26,645 | 365 | 60 |
| Remaining | 9,938 | 13,152 | 140,995 | 188 | 52 |

## Board breakdown

| Component | Placed ALMs | ALMs needed | Registers | M10K | DSP |
|---|---:|---:|---:|---:|---:|
| Graphics and bus adapter | 13,241.9 | 12,366.5 | 8,700 | 256 | 24 |
| MiSTer framework and rounding | 8,424.8 | 6,708.2 | 10,893 | 51 | 33 |
| Sound | 3,367.2 | 3,213.6 | 2,395 | 6 | 1 |
| CPU | 3,087.2 | 2,984.5 | 1,262 | 35 | 2 |
| Core wrapper, input and host interface | 1,159 | 937.5 | 1,509 | 0 | 0 |
| DMA lists and arbitration | 901.4 | 831.7 | 737 | 0 | 0 |
| System I/O including text storage | 732.6 | 716.2 | 583 | 9 | 0 |
| Other machine logic and file loaders | 628.3 | 607.6 | 214 | 0 | 0 |
| SDRAM | 284.2 | 263.2 | 211 | 0 | 0 |
| Microcode loader | 85.5 | 78.4 | 72 | 0 | 0 |
| Startup video | 43.8 | 33.2 | 46 | 8 | 0 |
| Interrupts | 16.1 | 17.4 | 23 | 0 | 0 |

## Graphics detail

| Component | Placed ALMs | ALMs needed | Registers | M10K | DSP |
|---|---:|---:|---:|---:|---:|
| vr_pp:u_pp | 4,343.1 | 4,137.2 | 2,277 | 19 | 15 |
| vr_control:u_control | 3,382.7 | 3,107.4 | 2,189 | 0 | 0 |
| vr_cp:u_cp | 2,746.8 | 2,471.9 | 2,145 | 66 | 7 |
| vr_scratch:u_scratch | 996.5 | 951.2 | 435 | 144 | 0 |
| vr_palette:u_palette | 627 | 619 | 555 | 4 | 0 |
| vr_blitter:u_blitter | 372.2 | 349.9 | 352 | 0 | 2 |
| vr_ddr_bridge:u_ddr_bridge | 161.9 | 159.7 | 143 | 0 | 0 |
| vr_scanout:u_scanout | 144.7 | 129.7 | 156 | 4 | 0 |
| stream_copper:u_copper | 129.2 | 119.6 | 131 | 16 | 0 |
| linear_display:u_compose | 92.2 | 83.3 | 111 | 0 | 0 |
| vr_fabric:u_fabric | 80.8 | 79.3 | 14 | 0 | 0 |
| vr_refill:u_refill | 75.1 | 67.1 | 75 | 2 | 0 |
| vr_drain:u_drain | 36.8 | 37 | 50 | 1 | 0 |
| Rounding | -0.1 | 0.5 | 0 | 0 | 0 |

## CPU detail

| Component | Placed ALMs | ALMs needed | Registers | M10K | DSP |
|---|---:|---:|---:|---:|---:|
| Parent and residual | 973.5 | 936.1 | 382 | 0 | 0 |
| cons32_stack:stack_unit | 850.2 | 816.6 | 332 | 0 | 0 |
| cons32_fetch:fetch_unit | 394.2 | 380.9 | 181 | 0 | 0 |
| cons32_alu:alu | 373.8 | 367.1 | 0 | 0 | 2 |
| cons32_bus:bus_unit | 273.3 | 263.7 | 146 | 0 | 0 |
| cons32_context:context_unit | 162.5 | 161.8 | 221 | 0 | 0 |
| cons32_word_valid:program_check | 29.7 | 28.3 | 0 | 0 | 0 |
| altdpram:m_regs_rtl_0 | 20 | 20 | 0 | 0 | 0 |
| altdpram:returns_rtl_0 | 10 | 10 | 0 | 0 | 0 |
| altsyncram:a_regs_rtl_0 | 0 | 0 | 0 | 1 | 0 |
| altsyncram:control_store_rtl_0 | 0 | 0 | 0 | 32 | 0 |
| altsyncram:dispatch_store_rtl_0 | 0 | 0 | 0 | 2 | 0 |

## Audio detail

| Component | Placed ALMs | ALMs needed | Registers | M10K | DSP |
|---|---:|---:|---:|---:|---:|
| gus_device:samples | 1,358.3 | 1,299 | 695 | 6 | 1 |
| Parent and residual | 490 | 458.9 | 296 | 0 | 0 |
| cons32_voice:voices[7].voice | 200 | 192.6 | 173 | 0 | 0 |
| cons32_voice:voices[1].voice | 191 | 179.9 | 184 | 0 | 0 |
| cons32_voice:voices[0].voice | 190.4 | 185.7 | 178 | 0 | 0 |
| cons32_voice:voices[3].voice | 189 | 177.8 | 173 | 0 | 0 |
| cons32_voice:voices[4].voice | 188.6 | 177.5 | 174 | 0 | 0 |
| cons32_voice:voices[6].voice | 188.3 | 181.2 | 173 | 0 | 0 |
| cons32_voice:voices[2].voice | 187.8 | 181.9 | 175 | 0 | 0 |
| cons32_voice:voices[5].voice | 183.8 | 179.1 | 174 | 0 | 0 |

## System I/O detail

| Component | Placed ALMs | ALMs needed | Registers | M10K | DSP |
|---|---:|---:|---:|---:|---:|
| cons32_disk:disk | 294.9 | 287.7 | 278 | 1 | 0 |
| cons32_text_rows:text_rows | 165.8 | 163.5 | 38 | 8 | 0 |
| Parent and residual | 102.7 | 98.8 | 35 | 0 | 0 |
| cons32_input_fifo:fifo | 58.7 | 57.7 | 71 | 0 | 0 |
| cons32_timer:timers[1].timer | 55.3 | 54.1 | 82 | 0 | 0 |
| cons32_timer:timers[0].timer | 55.2 | 54.4 | 79 | 0 | 0 |

## Timing

Worst values across corners. Negative slack fails timing.

| Clock | Setup slack (ns) | Hold slack (ns) |
|---|---:|---:|
| FPGA_CLK1_50 | +8.669 | +0.164 |
| FPGA_CLK2_50 | -8.299 | -1.886 |
| cons32_cpu | -32.576 | -6.755 |
| emu / mem_pll / general[0].gpll~PLL_OUTPUT_COUNTER / divclk | -17.987 | +0.128 |
| emu / mem_pll / general[1].gpll~PLL_OUTPUT_COUNTER / divclk | -5.435 | +0.116 |
| emu / mem_pll / general[2].gpll~PLL_OUTPUT_COUNTER / divclk | -19.966 | +0.108 |
| pll_audio / pll_audio_inst / altera_pll_i / general[0].gpll~PLL_OUTPUT_COUNTER / divclk | +13.003 | +0.098 |
| pll_hdmi / pll_hdmi_inst / altera_pll_i / cyclonev_pll / counter[0].output_counter / divclk | -0.044 | +0.107 |
| spi_sck | +5.876 | +0.157 |
| sysmem / fpga_interfaces / clocks_resets / h2f_user0_clk | -8.639 | +0.114 |
| xsds_ck | -27.426 | -1.101 |

## Paths to address before hardware use

All 408 external SDRAM checks ran across four operating conditions.
Worst read setup was −32.576 ns and read hold was +1.162 ns. Worst data
drive setup and hold were −20.950 and −0.711 ns. Worst command setup
and hold were −27.426 and −1.101 ns. The dedicated SDRAM timing check
failed.

* The worst CPU setup path launches at SDRAM_DQ[2] and reaches the CPU
  bus address register. The relationship gives it 7.816 ns. The CPU period
  alone does not describe this path.
* The first DMA list's COPY direction register reaches SDRAM_nCS and also
  appears on the worst paths into the 128 MHz memory and 64 MHz graphics
  clock domains. Check request registration and the sample point at each
  interface before changing timing constraints.
* The worst CPU hold path crosses from video measurement into the host
  interface. Review the clock crossing and data stability. Additional
  failures include the HPS memory interface, OSD and board status outputs.

Reproduce the measurements with [the compact build](README.md#compact-v2).
Use the Quartus fit report's resource usage by entity, the timing summary
and the per-pin report. The build script reports failure on negative
SDRAM slack even if assembly succeeded.
