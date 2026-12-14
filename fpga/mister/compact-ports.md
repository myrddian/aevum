<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact board port contract

The table covers the production hierarchy rooted at `cons32_machine`.
Each row counts all bits in one direction, including clocks, resets and
packed fields. Bidirectional pins appear once. Repeated instances with
identical ports share a row. The counts describe module boundaries and
cannot be added to obtain a package pin count. See [ADR 0050](../../docs/adr/0050-mister-compact-v2.md)
for ownership and transfer timing. The [bus test](../test/compact/bus.sh)
compares these names, directions and widths with the elaborated design.

| Module | Direction | Bits | Ports and widths |
|---|---|---:|---|
| `cons32_alu` | input | 78 | `l[32]`, `m[32]`, `op[4]`, `position[5]`, `width_minus_one[5]` |
| `cons32_alu` | output | 35 | `flags[3]`, `value[32]` |
| `cons32_audio_endpoint` | input | 85 | `aux_accept[1]`, `aux_other[1]`, `aux_q[32]`, `aux_reply[1]`, `clk[1]`, `clk_mem[1]`, `data[32]`, `guest_edge[1]`, `offset[12]`, `request[1]`, `reset[1]`, `write[1]` |
| `cons32_audio_endpoint` | output | 124 | `aux_data[32]`, `aux_valid[1]`, `aux_word[19]`, `aux_write[1]`, `error[1]`, `irq[1]`, `left[16]`, `rdata[32]`, `ready[1]`, `refusal[3]`, `right[16]`, `tick[1]` |
| `cons32_boot_video` | input | 50 | `cpu_clk[1]`, `data[32]`, `lanes[4]`, `video_clk[1]`, `word_index[11]`, `write_text[1]` |
| `cons32_boot_video` | output | 27 | `de[1]`, `hs[1]`, `rgb[24]`, `vs[1]` |
| `cons32_bus` | input | 219 | `address[32]`, `allow_prefetch[1]`, `bus_error[1]`, `bus_refused[1]`, `cancel_prefetch[1]`, `clk[1]`, `fault_control[1]`, `halt_bus[1]`, `host_hold[1]`, `m_data[32]`, `mem[3]`, `prefetch_addr[32]`, `ready[1]`, `refusal_reason[8]`, `reset[1]`, `rpop[1]`, `rpush[1]`, `rsp[32]`, `stack_addr[32]`, `stack_data[32]`, `start_fill[1]`, `start_own[1]`, `start_spill[1]`, `want_prefetch[1]` |
| `cons32_bus` | output | 112 | `addr[32]`, `busy_next[1]`, `command[2]`, `data[32]`, `explicit_reply[1]`, `failed[1]`, `fetching[1]`, `fill_done[1]`, `free_after_sample[1]`, `lanes[4]`, `own_done[1]`, `prefetch_done[1]`, `refused[1]`, `spill_done[1]`, `waited[32]` |
| `cons32_compact_seq` | input | 44 | `advance[1]`, `bus_fault[1]`, `clk[1]`, `complete[1]`, `data_in[32]`, `reg_read[1]`, `reg_write[1]`, `regno[5]`, `reset[1]` |
| `cons32_compact_seq` | output | 102 | `address[32]`, `command[2]`, `event_irq[1]`, `readback[32]`, `refusal[3]`, `write_data[32]` |
| `cons32_context` | input | 250 | `address[32]`, `clk[1]`, `clocks[64]`, `ctx_write[1]`, `explicit_reply[1]`, `fetch_fault_address[32]`, `fetch_fault_pc[32]`, `fetch_memory_fault[1]`, `ir_address[32]`, `read_clock_lo[1]`, `reason[8]`, `refused[1]`, `reset[1]`, `retire[1]`, `selector[8]`, `store[1]`, `value[32]`, `vector_memory[1]` |
| `cons32_context` | output | 289 | `clock_high_latch[32]`, `ctx_value[32]`, `fault_address[32]`, `fault_cause[32]`, `fault_control[1]`, `fault_count[32]`, `fault_first[32]`, `fault_kind[32]`, `fault_pc[32]`, `fault_reply[32]` |
| `cons32_cp` | input | 102 | `blit_done[1]`, `blit_error[1]`, `blit_ready[1]`, `cancel[1]`, `cfg_ready[1]`, `clk[1]`, `commit[1]`, `front[1]`, `group_done[1]`, `group_error[1]`, `group_ready[1]`, `host_be[4]`, `host_commit[1]`, `host_data[32]`, `host_index[13]`, `host_req[1]`, `issue_hold[1]`, `permit[1]`, `replay[1]`, `reset[1]`, `retire_ready[1]`, `row_data[32]`, `row_done[1]`, `row_error[1]`, `row_ready[1]` |
| `cons32_cp` | output | 234 | `blit_data[32]`, `blit_valid[1]`, `cfg_addr[9]`, `cfg_data[32]`, `cfg_valid[1]`, `code[4]`, `complete[1]`, `editable[1]`, `events[34]`, `failed[1]`, `group_mask[4]`, `group_valid[1]`, `group_word[14]`, `group_x[8]`, `group_y[12]`, `host_q[32]`, `host_ready[1]`, `index[10]`, `initialized[1]`, `last_pc[4]`, `pending[1]`, `row_addr[24]`, `row_managed[1]`, `row_valid[1]`, `running[1]`, `started[1]`, `validating[1]`, `verdict[1]` |
| `cons32_cpu` | input | 225 | `bus_error[1]`, `bus_rdata[32]`, `bus_ready[1]`, `bus_refused[1]`, `clk[1]`, `control_we[1]`, `deny_own[1]`, `deny_prefetch[1]`, `dispatch_we[1]`, `external_addr[32]`, `external_data[32]`, `external_length[32]`, `external_store[1]`, `external_write[1]`, `host_hold[1]`, `irq[1]`, `program_addr[12]`, `program_data[64]`, `refusal_reason[8]`, `reset[1]` |
| `cons32_cpu` | output | 142 | `bus_addr[32]`, `bus_command[2]`, `bus_lanes[4]`, `bus_waited[32]`, `bus_wdata[32]`, `event_code[2]`, `next_busy[1]`, `next_edge[32]`, `phase[3]`, `program_accepted[1]`, `stopping[1]` |
| `cons32_disk` | input | 178 | `ack[1]`, `advance[1]`, `buffer_addr[8]`, `buffer_data[16]`, `buffer_wr[1]`, `clk[1]`, `clk_mem[1]`, `cmd[2]`, `data[32]`, `image_bytes[64]`, `lanes[4]`, `list_start[1]`, `list_target[32]`, `mount[1]`, `offset[10]`, `readonly_image[1]`, `reset[1]`, `selected[1]` |
| `cons32_disk` | output | 89 | `buffer_q[16]`, `idle[1]`, `irq_event[1]`, `q[32]`, `read_done[1]`, `read_failed[1]`, `refusal[3]`, `sd_lba[32]`, `sd_rd[1]`, `sd_wr[1]` |
| `cons32_download` | input | 48 | `accepted[1]`, `address[27]`, `clk[1]`, `data[16]`, `download[1]`, `reset[1]`, `wr[1]` |
| `cons32_download` | output | 79 | `control_we[1]`, `dispatch_we[1]`, `loaded[1]`, `program_addr[12]`, `program_data[64]` |
| `cons32_dual_cpu_port` | input | 111 | `advance[1]`, `bus_fault[1]`, `clk[1]`, `cpu_address[32]`, `cpu_busy_next[1]`, `cpu_command[2]`, `cpu_data[32]`, `cpu_lanes[4]`, `cpu_waited[2]`, `rdata[32]`, `ready[1]`, `reset[1]`, `terminal_edge[1]` |
| `cons32_dual_cpu_port` | output | 113 | `address[32]`, `command[2]`, `cpu_error[1]`, `cpu_hold[1]`, `cpu_rdata[32]`, `cpu_ready[1]`, `event_irq[1]`, `lanes[4]`, `list_owner[1]`, `prefetch_hold[1]`, `refusal[3]`, `waited[2]`, `wdata[32]` |
| `cons32_dual_soc` | input | 87 | `bus_fault[1]`, `bus_refusal[3]`, `clk[1]`, `cold[1]`, `download[1]`, `file_address[27]`, `file_data[16]`, `gfx_hold[1]`, `irq[1]`, `rdata[32]`, `ready[1]`, `reset[1]`, `wr[1]` |
| `cons32_dual_soc` | output | 78 | `address[32]`, `command[2]`, `dma_owner[1]`, `event_irq[1]`, `lanes[4]`, `loaded[1]`, `phase[3]`, `waited[2]`, `wdata[32]` |
| `cons32_envelope` | input | 38 | `ad[8]`, `clk[1]`, `frame[1]`, `gate[1]`, `gate_change[1]`, `next_ad[8]`, `next_sr[8]`, `rates_write[1]`, `reset[1]`, `sr[8]` |
| `cons32_envelope` | output | 16 | `frame_level[8]`, `level[8]` |
| `cons32_fetch` | input | 205 | `arriving[1]`, `bus_error[1]`, `bus_rdata[32]`, `clk[1]`, `discard_operand[1]`, `dispatch[1]`, `entry_missing[1]`, `external_addr[32]`, `external_length[32]`, `external_write[1]`, `fetching[1]`, `interrupt_pending[1]`, `new_npc[32]`, `reset[1]`, `set_npc[1]`, `sleep[1]`, `snoop[1]`, `snoop_addr[32]`, `snoop_length[32]` |
| `cons32_fetch` | output | 290 | `admitted[1]`, `bad_slot[1]`, `dispatch_fault[4]`, `dispatch_index[10]`, `dispatch_pc[32]`, `fault_addr[32]`, `flush[1]`, `ir[8]`, `ir_address[32]`, `native_count[64]`, `native_length[3]`, `native_mode[1]`, `npc[32]`, `operand[32]`, `operand_valid[1]`, `queued[2]`, `request[1]`, `request_addr[32]`, `take_irq[1]` |
| `cons32_input_fifo` | input | 36 | `clk[1]`, `event_word[32]`, `pop[1]`, `push[1]`, `reset[1]` |
| `cons32_input_fifo` | output | 71 | `count[6]`, `dropped[32]`, `front[32]`, `level_irq[1]` |
| `cons32_input_tram` | input | 156 | `clk[1]`, `rd_addr[64]`, `rd_mask[4]`, `rd_valid[1]`, `reset[1]`, `wr_data[64]`, `wr_mask[8]`, `wr_row[13]` |
| `cons32_input_tram` | output | 35 | `initialized[1]`, `rd_data[32]`, `rd_done[1]`, `rd_ready[1]` |
| `cons32_io_ram` | input | 54 | `clk[1]`, `clk_mem[1]`, `data[32]`, `enables[4]`, `rd_addr[8]`, `wr_addr[8]` |
| `cons32_io_ram` | output | 32 | `q[32]` |
| `cons32_io_ram` | input | 60 | `clk[1]`, `clk_mem[1]`, `data[32]`, `enables[4]`, `rd_addr[11]`, `wr_addr[11]` |
| `cons32_io_ram` | output | 32 | `q[32]` |
| `cons32_irq` | input | 28 | `clk[1]`, `data[11]`, `events[11]`, `regno[2]`, `request[1]`, `reset[1]`, `write[1]` |
| `cons32_irq` | output | 13 | `irq[1]`, `readback[11]`, `refused[1]` |
| `cons32_machine` | input | 245 | `ack[1]`, `buffer_addr[8]`, `buffer_data[16]`, `buffer_wr[1]`, `clk_mem[1]`, `cold[1]`, `ddram_rev[66]`, `download[1]`, `event_word[32]`, `file_address[27]`, `file_data[16]`, `gfx_clk[1]`, `image_bytes[64]`, `input_push[1]`, `mount[1]`, `native_dl[1]`, `readonly_image[1]`, `rom_dl[1]`, `scaler_rev[2]`, `video_clk[1]`, `warm[1]`, `wr[1]` |
| `cons32_machine` | output | 325 | `SDRAM_A[13]`, `SDRAM_BA[2]`, `SDRAM_CLK[1]`, `SDRAM_nCAS[1]`, `SDRAM_nCS[1]`, `SDRAM_nRAS[1]`, `SDRAM_nWE[1]`, `audio_left[16]`, `audio_right[16]`, `buffer_q[16]`, `cpu_clk[1]`, `ddram_fwd[112]`, `de[1]`, `file_wait[1]`, `hs[1]`, `initialized[1]`, `loaded[1]`, `phase[3]`, `rgb[24]`, `scaler_fwd[77]`, `sd_lba[32]`, `sd_rd[1]`, `sd_wr[1]`, `vs[1]` |
| `cons32_machine` | inout | 16 | `SDRAM_DQ[16]` |
| `cons32_native_loader` | input | 49 | `clk[1]`, `cold[1]`, `download[1]`, `file_address[27]`, `file_data[16]`, `initialized[1]`, `ready[1]`, `wr[1]` |
| `cons32_native_loader` | output | 71 | `address[32]`, `data[32]`, `hold_cpu[1]`, `lanes[4]`, `request[1]`, `stall[1]` |
| `cons32_pp` | input | 175 | `active[4]`, `cfg_addr[7]`, `cfg_data[32]`, `cfg_we[1]`, `clk[1]`, `dst[32]`, `group_x[8]`, `last_pc[4]`, `out_ready[1]`, `req_ready[1]`, `reset[1]`, `row_y[12]`, `rsp_data[64]`, `rsp_fault[1]`, `rsp_present[4]`, `rsp_valid[1]`, `start[1]` |
| `cons32_pp` | output | 145 | `idle[1]`, `out_data[32]`, `out_fault[1]`, `out_mask[4]`, `out_valid[1]`, `req_kind[2]`, `req_mask[4]`, `req_offset[96]`, `req_slot[3]`, `req_valid[1]` |
| `cons32_ram_bus` | input | 78 | `address[32]`, `age[2]`, `command[2]`, `cpu_clk[1]`, `external_age[1]`, `hold[1]`, `initialized[1]`, `lanes[4]`, `memory_data[32]`, `reset[1]`, `rom_upload[1]` |
| `cons32_ram_bus` | output | 36 | `error[1]`, `finish_write[1]`, `rdata[32]`, `ready[1]`, `start_read[1]` |
| `cons32_sdram` | input | 132 | `address[32]`, `age[2]`, `aux_data[32]`, `aux_urgent[1]`, `aux_valid[1]`, `aux_word[19]`, `aux_write[1]`, `clk_mem[1]`, `command[2]`, `cpu_reset[1]`, `external_age[1]`, `host_hold[1]`, `lanes[4]`, `power_reset[1]`, `rom_upload[1]`, `wdata[32]` |
| `cons32_sdram` | output | 92 | `SDRAM_A[13]`, `SDRAM_BA[2]`, `SDRAM_CLK[1]`, `SDRAM_nCAS[1]`, `SDRAM_nCS[1]`, `SDRAM_nRAS[1]`, `SDRAM_nWE[1]`, `aux_accept[1]`, `aux_other[1]`, `aux_q[32]`, `aux_reply[1]`, `cpu_clk[1]`, `error[1]`, `guest_edge[1]`, `initialized[1]`, `rdata[32]`, `ready[1]` |
| `cons32_sdram` | inout | 16 | `SDRAM_DQ[16]` |
| `cons32_sector_buffer` | input | 74 | `clk[1]`, `clk_mem[1]`, `cpu_addr[7]`, `cpu_data[32]`, `cpu_write[1]`, `host_addr[8]`, `host_data[16]`, `host_sending[1]`, `host_write[1]`, `lanes[4]`, `publish[1]`, `reset[1]` |
| `cons32_sector_buffer` | output | 48 | `cpu_q[32]`, `host_q[16]` |
| `cons32_single_dma` | input | 74 | `clear_progress[1]`, `clk[1]`, `desc_base[30]`, `descriptor[8]`, `dispatch[1]`, `rdata[32]`, `step[1]` |
| `cons32_single_dma` | output | 71 | `base_word[30]`, `last_write[1]`, `offset[19]`, `progress[19]`, `read_payload[1]`, `write_payload[1]` |
| `cons32_stack` | input | 235 | `a_addr[8]`, `abandon[1]`, `bus_addr[32]`, `bus_lanes[4]`, `bus_rdata[32]`, `bus_wdata[32]`, `clk[1]`, `dest[8]`, `fill_done[1]`, `issue[1]`, `l_sel[2]`, `m_sel[5]`, `mem[3]`, `mem_addr[32]`, `operand[32]`, `operand_valid[1]`, `operation[2]`, `own_needed[1]`, `own_store[1]`, `reset[1]`, `retire[1]`, `space_write[1]`, `spill_done[1]`, `value[32]` |
| `cons32_stack` | output | 367 | `bad_depth[1]`, `buffered[7]`, `deep_value[32]`, `ds_base[32]`, `ds_limit[32]`, `dsp[32]`, `nos[32]`, `rs_base[32]`, `rs_limit[32]`, `rsp[32]`, `stack_addr[32]`, `stack_data[32]`, `stack_ready[1]`, `stack_vector[3]`, `start_fill[1]`, `start_own[1]`, `start_spill[1]`, `tos[32]` |
| `cons32_stack_ram` | input | 85 | `clk[1]`, `pending_data[32]`, `pending_slot[6]`, `read_addr[6]`, `snoop_pending[1]`, `write_addr[6]`, `write_data[32]`, `write_enable[1]` |
| `cons32_stack_ram` | output | 32 | `read_data[32]` |
| `cons32_system_io` | input | 267 | `ack[1]`, `address[32]`, `advance[1]`, `buffer_addr[8]`, `buffer_data[16]`, `buffer_wr[1]`, `clk[1]`, `clk_mem[1]`, `cmd[2]`, `console_locked[1]`, `console_target[32]`, `data[32]`, `disk_locked[1]`, `disk_target[32]`, `event_word[32]`, `image_bytes[64]`, `lanes[4]`, `list_owner[1]`, `mount[1]`, `push[1]`, `readonly_image[1]`, `reset[1]`, `start_disk[1]` |
| `cons32_system_io` | output | 95 | `buffer_q[16]`, `disk_done[1]`, `disk_failed[1]`, `disk_idle[1]`, `error[1]`, `irq_events[4]`, `readback[32]`, `refusal[3]`, `sd_lba[32]`, `sd_rd[1]`, `sd_wr[1]`, `selected[1]`, `text_selected[1]` |
| `cons32_text_rows` | input | 51 | `clk[1]`, `clk_mem[1]`, `data[32]`, `index[11]`, `lanes[4]`, `reset[1]`, `wr[1]` |
| `cons32_text_rows` | output | 32 | `q[32]` |
| `cons32_timer` | input | 37 | `acknowledge[1]`, `advance[1]`, `clk[1]`, `data[32]`, `reset[1]`, `write_period[1]` |
| `cons32_timer` | output | 66 | `expiry[1]`, `pending[1]`, `period[32]`, `remaining[32]` |
| `cons32_video_port` | input | 143 | `address[32]`, `clk[1]`, `command[2]`, `cpu_clk[1]`, `ddram_rev[66]`, `lanes[4]`, `list_owner[1]`, `machine_reset[1]`, `power_reset[1]`, `scaler_rev[2]`, `wdata[32]` |
| `cons32_video_port` | output | 232 | `ddram_fwd[112]`, `fault[1]`, `initialized[1]`, `irq10[1]`, `irq6[1]`, `irq9[1]`, `pause_guest[1]`, `rdata[32]`, `ready[1]`, `reason[3]`, `scaler_fwd[77]`, `selected[1]` |
| `cons32_voice` | input | 42 | `clk[1]`, `data[32]`, `frame[1]`, `prev_rise[1]`, `prev_sign[1]`, `regno[4]`, `reset[1]`, `wr[1]` |
| `cons32_voice` | output | 76 | `amplitude[16]`, `envelope[8]`, `filtered[1]`, `pan[8]`, `phase_sign[1]`, `readback[32]`, `rise[1]`, `valid[1]`, `volume[8]` |
| `cons32_word_valid` | input | 64 | `word[64]` |
| `cons32_word_valid` | output | 1 | `valid[1]` |
| `cp_score` | input | 22 | `band[1]`, `blit_done[1]`, `blit_error[1]`, `blit_take[1]`, `clear[1]`, `clk[1]`, `dst[3]`, `group_done[1]`, `group_error[1]`, `group_take[1]`, `managed[1]`, `reset[1]`, `row_done[1]`, `row_error[1]`, `row_managed[1]`, `row_take[1]`, `source_used[1]`, `src[3]` |
| `cp_score` | output | 6 | `blit_ok[1]`, `broken[1]`, `group_ok[1]`, `pp_free[1]`, `quiet[1]`, `row_ok[1]` |
| `cp_store` | input | 81 | `active[1]`, `clk[1]`, `ea[13]`, `host_be[4]`, `host_commit[1]`, `host_data[32]`, `host_index[13]`, `host_req[1]`, `reset[1]`, `swap[1]`, `va[13]` |
| `cp_store` | output | 99 | `copying[1]`, `eq[32]`, `host_q[32]`, `host_ready[1]`, `initialized[1]`, `vq[32]` |
| `cp_transfer` | input | 97 | `beat[3]`, `clk[1]`, `front[1]`, `load[1]`, `load_d[1]`, `load_s[1]`, `number[4]`, `op[3]`, `pages[48]`, `q[32]`, `reset[1]`, `start[1]` |
| `cp_transfer` | output | 55 | `done[1]`, `dst[3]`, `error[4]`, `omit[1]`, `slot_d[5]`, `slot_s[5]`, `source_used[1]`, `src[3]`, `word_out[32]` |
| `cp_walk` | input | 79 | `blit_done[1]`, `blit_error[1]`, `blit_ready[1]`, `cfg_ready[1]`, `clk[1]`, `front[1]`, `group_done[1]`, `group_error[1]`, `group_ready[1]`, `launch[1]`, `metadata[1]`, `q[32]`, `reset[1]`, `row_data[32]`, `row_done[1]`, `row_error[1]`, `row_ready[1]` |
| `cp_walk` | output | 207 | `address[13]`, `blit_data[32]`, `blit_valid[1]`, `cfg_addr[9]`, `cfg_data[32]`, `cfg_valid[1]`, `done[1]`, `events[34]`, `failed[1]`, `group_mask[4]`, `group_valid[1]`, `group_word[14]`, `group_x[8]`, `group_y[12]`, `index[10]`, `last_pc[4]`, `reason[4]`, `row_addr[24]`, `row_managed[1]`, `row_valid[1]` |
| `gus12` | input | 122 | `clk[1]`, `data[32]`, `done[1]`, `offset[12]`, `q[32]`, `request[1]`, `reset[1]`, `synth_sample[41]`, `write[1]` |
| `gus12` | output | 121 | `error[1]`, `irq[1]`, `left[16]`, `oscillator[3]`, `rdata[32]`, `ready[1]`, `right[16]`, `store[1]`, `tick[1]`, `valid[1]`, `wdata[32]`, `word_addr[16]` |
| `gus_device` | input | 126 | `aux_accept[1]`, `aux_other[1]`, `aux_q[32]`, `aux_reply[1]`, `clk[1]`, `clk_mem[1]`, `data[32]`, `guest_edge[1]`, `offset[12]`, `request[1]`, `reset[1]`, `synth_sample[41]`, `write[1]` |
| `gus_device` | output | 124 | `aux_data[32]`, `aux_valid[1]`, `aux_word[19]`, `aux_write[1]`, `error[1]`, `irq[1]`, `left[16]`, `oscillator[3]`, `rdata[32]`, `ready[1]`, `right[16]`, `tick[1]` |
| `gus_mix` | input | 145 | `clk[1]`, `cutoff[11]`, `feed[1]`, `filtered[1]`, `finish[1]`, `fraction[16]`, `master[16]`, `mode[3]`, `neighbour[16]`, `pan[8]`, `point[16]`, `reset[1]`, `resonance[4]`, `start[1]`, `synth_sample[41]`, `volume[8]` |
| `gus_mix` | output | 36 | `busy[1]`, `left[16]`, `oscillator[3]`, `right[16]` |
| `gus_port` | input | 89 | `aux_accept[1]`, `aux_other[1]`, `aux_q[32]`, `aux_reply[1]`, `clk[1]`, `clk_mem[1]`, `guest_edge[1]`, `reset[1]`, `store[1]`, `valid[1]`, `wdata[32]`, `word_addr[16]` |
| `gus_port` | output | 86 | `aux_data[32]`, `aux_valid[1]`, `aux_word[19]`, `aux_write[1]`, `done[1]`, `q[32]` |
| `linear_display` | input | 130 | `apply_fwd[1]`, `blank_fwd[1]`, `clk[1]`, `colour_rev[1]`, `compose_bus_fwd[2]`, `enabled_fwd[1]`, `host_fwd[19]`, `indexed_rev[10]`, `moves_rev[33]`, `reset[1]`, `scan_fwd[3]`, `view_fwd[25]`, `write_data_fwd[32]` |
| `linear_display` | output | 114 | `colour_fwd[10]`, `compose_bus_rev_data[32]`, `compose_bus_rev_initialized[1]`, `indexed_fwd[21]`, `moves_fwd[2]`, `picture_fwd[2]`, `scan_begin_fwd[3]`, `state_word_fwd[43]` |
| `risk_bands` | input | 67 | `clk[1]`, `data[32]`, `enable[4]`, `raddr[14]`, `read[1]`, `reset[1]`, `waddr[14]` |
| `risk_bands` | output | 34 | `initialized[1]`, `valid[1]`, `value[32]` |
| `risk_mapram` | input | 138 | `clk[1]`, `rd_addr[52]`, `rd_mask[4]`, `rd_valid[1]`, `reset[1]`, `wr_data[64]`, `wr_mask[4]`, `wr_row[11]` |
| `risk_mapram` | output | 67 | `initialized[1]`, `rd_data[64]`, `rd_done[1]`, `rd_ready[1]` |
| `risk_refill` | input | 96 | `address[24]`, `clk[1]`, `data[64]`, `fault[1]`, `give[1]`, `half[1]`, `invalidate[1]`, `read[1]`, `reset[1]`, `taken[1]` |
| `risk_refill` | output | 41 | `base[21]`, `done[1]`, `failed[1]`, `ready[1]`, `request[1]`, `value[16]` |
| `stream_copper` | input | 58 | `apply_fwd[1]`, `clk[1]`, `copper_bus_fwd_commit_io[1]`, `copper_bus_fwd_request[1]`, `host_fwd[19]`, `moves_fwd[2]`, `reset[1]`, `write_data_fwd[32]` |
| `stream_copper` | output | 68 | `copper_bus_rev_data[32]`, `copper_bus_rev_initialized[1]`, `copper_bus_rev_locked[1]`, `enabled_fwd[1]`, `moves_rev[33]` |
| `surface` | input | 181 | `base[32]`, `clk[1]`, `flags[32]`, `pages[48]`, `pair_valid[1]`, `reserved[1]`, `reset[1]`, `size[32]`, `start[1]`, `stride[32]` |
| `surface` | output | 31 | `busy[1]`, `done[1]`, `extent[25]`, `reason[4]` |
| `v2_review` | input | 147 | `authority_fwd[4]`, `clk[1]`, `ddram_rev[66]`, `guest_fwd[71]`, `reset[1]`, `scaler_rev[2]`, `timebase_fwd[2]` |
| `v2_review` | output | 233 | `authority_rev[2]`, `ddram_fwd[112]`, `guest_rev[38]`, `scaler_fwd[77]`, `timebase_rev[4]` |
| `vr_blitter` | input | 150 | `clk[1]`, `issue_fwd[45]`, `local_copy_rev[35]`, `read_data_fwd[64]`, `reset[1]`, `transfer_rev[4]` |
| `vr_blitter` | output | 115 | `copy_fwd[3]`, `local_copy_fwd[53]`, `transfer_fwd[59]` |
| `vr_control` | input | 289 | `authority_fwd[4]`, `clk[1]`, `compose_bus_rev_data[32]`, `compose_bus_rev_initialized[1]`, `copper_bus_rev_data[32]`, `copper_bus_rev_initialized[1]`, `copper_bus_rev_locked[1]`, `dispatch_rev[7]`, `editing_rev_data[32]`, `editing_rev_initialized[1]`, `editing_rev_ready[1]`, `guest_fwd[71]`, `palette_bus_rev[33]`, `picture_fwd[2]`, `protection_fwd[28]`, `reset[1]`, `scrub_fwd[1]`, `startup_fwd[1]`, `timebase_fwd[2]`, `upload_rev[3]`, `validation_fwd[34]` |
| `vr_control` | output | 140 | `apply_fwd[1]`, `authority_rev[2]`, `blank_fwd[1]`, `compose_bus_fwd[2]`, `copper_bus_fwd_commit_io[1]`, `copper_bus_fwd_request[1]`, `dispatch_fwd[7]`, `editing_fwd[2]`, `guest_rev[38]`, `host_fwd[19]`, `palette_bus_fwd[2]`, `protection_rev[1]`, `timebase_rev[4]`, `upload_fwd[2]`, `view_fwd[25]`, `write_data_fwd[32]` |
| `vr_cp` | input | 100 | `clk[1]`, `copy_fwd[3]`, `dispatch_fwd[7]`, `editing_fwd[2]`, `host_fwd[19]`, `reset[1]`, `shade_fwd[35]`, `write_data_fwd[32]` |
| `vr_cp` | output | 120 | `dispatch_rev[7]`, `editing_rev_data[32]`, `editing_rev_initialized[1]`, `editing_rev_ready[1]`, `issue_fwd[45]`, `validation_fwd[34]` |
| `vr_ddr_bridge` | input | 165 | `backend_fwd[97]`, `clk[1]`, `ddram_rev[66]`, `reset[1]` |
| `vr_ddr_bridge` | output | 181 | `backend_rev[68]`, `ddram_fwd[112]`, `startup_fwd[1]` |
| `vr_drain` | input | 39 | `clk[1]`, `draining_rev_fault[1]`, `draining_rev_take[1]`, `draining_rev_visible[1]`, `reset[1]`, `upload_fwd[2]`, `write_data_fwd[32]` |
| `vr_drain` | output | 58 | `draining_fwd[55]`, `upload_rev[3]` |
| `vr_fabric` | input | 287 | `backend_rev[68]`, `clk[1]`, `draining_fwd[55]`, `fill_fwd[18]`, `protection_rev[1]`, `reset[1]`, `transfer_fwd[59]`, `video_fwd[84]` |
| `vr_fabric` | output | 205 | `backend_fwd[97]`, `cache_fwd[1]`, `draining_rev_fault[1]`, `draining_rev_take[1]`, `draining_rev_visible[1]`, `fill_rev[4]`, `protection_fwd[28]`, `read_data_fwd[64]`, `transfer_rev[4]`, `video_rev[4]` |
| `vr_palette` | input | 115 | `apply_fwd[1]`, `blank_fwd[1]`, `clk[1]`, `colour_fwd[10]`, `enabled_fwd[1]`, `host_fwd[19]`, `palette_bus_fwd[2]`, `reset[1]`, `rgb_rev[1]`, `scan_begin_fwd[3]`, `state_word_fwd[43]`, `write_data_fwd[32]` |
| `vr_palette` | output | 59 | `colour_rev[1]`, `palette_bus_rev[33]`, `rgb_fwd[25]` |
| `vr_pp` | input | 133 | `clk[1]`, `demand_rev[19]`, `issue_fwd[45]`, `local_rev[67]`, `reset[1]` |
| `vr_pp` | output | 132 | `demand_fwd[26]`, `local_fwd[71]`, `shade_fwd[35]` |
| `vr_refill` | input | 97 | `cache_fwd[1]`, `clk[1]`, `demand_fwd[26]`, `fill_rev[4]`, `read_data_fwd[64]`, `reset[1]` |
| `vr_refill` | output | 37 | `demand_rev[19]`, `fill_fwd[18]` |
| `vr_scanout` | input | 146 | `clk[1]`, `indexed_fwd[21]`, `read_data_fwd[64]`, `reset[1]`, `rgb_fwd[25]`, `scaler_rev[2]`, `scan_begin_fwd[3]`, `video_rev[4]`, `view_fwd[25]` |
| `vr_scanout` | output | 175 | `indexed_rev[10]`, `rgb_rev[1]`, `scaler_fwd[77]`, `scan_fwd[3]`, `video_fwd[84]` |
| `vr_scratch` | input | 126 | `clk[1]`, `local_copy_fwd[53]`, `local_fwd[71]`, `reset[1]` |
| `vr_scratch` | output | 103 | `local_copy_rev[35]`, `local_rev[67]`, `scrub_fwd[1]` |
