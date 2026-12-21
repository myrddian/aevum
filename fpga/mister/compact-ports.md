<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact board port contract

The table covers the hierarchy rooted at `cons32_machine` and the wrapper's
[board synchronizers](../../archive/adr/0056-mister-wrapper.md).
Each row counts all bits in one direction, including clocks, resets and
packed fields. Bidirectional pins appear once. Repeated instances with
identical ports share a row. The counts describe module boundaries and
cannot be added to obtain a package pin count. See [the CSC link contract](csc-io.md), [CPU ports](../../archive/mister-builds/cpu-ports-68.md) and [split execution](../processor/split/integration.md)
for ownership and transfer timing. The [bus test](../test/compact/bus.sh)
compares these names, directions and widths with the elaborated design.

| Module | Direction | Bits | Ports and widths |
|---|---|---:|---|
| `cons32_adapter` | input | 86 | `advance[1]`, `capacity[32]`, `clk[1]`, `data[32]`, `host_done[1]`, `host_failed[1]`, `loaded[1]`, `mount[10]`, `put[1]`, `readonly[1]`, `regno[4]`, `reset[1]` |
| `cons32_adapter` | output | 119 | `accept[1]`, `active[4]`, `irq_event[1]`, `lba[32]`, `q[32]`, `reply_addr[7]`, `reply_data[32]`, `reply_lanes[4]`, `reply_write[1]`, `state[3]`, `step[1]`, `writing[1]` |
| `cons32_adapter_decode` | input | 151 | `attention[1]`, `capacity[32]`, `cdb[96]`, `readonly[1]`, `sense_asc[8]`, `sense_key[4]`, `sense_target[4]`, `sense_valid[1]`, `target[4]` |
| `cons32_adapter_decode` | output | 83 | `asc[8]`, `check[1]`, `clear_sense[1]`, `consume_attention[1]`, `count[6]`, `key[4]`, `kind[2]`, `residue[25]`, `respond[1]`, `timeout[1]`, `transfer[1]`, `value[32]` |
| `cons32_adapter_reply` | input | 44 | `advance[1]`, `clk[1]`, `count[6]`, `kind[2]`, `reset[1]`, `start[1]`, `value[32]` |
| `cons32_adapter_reply` | output | 45 | `addr[7]`, `done[1]`, `lanes[4]`, `word[32]`, `write[1]` |
| `cons32_alu` | input | 78 | `l[32]`, `m[32]`, `op[4]`, `position[5]`, `width_minus_one[5]` |
| `cons32_alu` | output | 35 | `flags[3]`, `value[32]` |
| `cons32_audio_endpoint` | input | 84 | `aux_accept[1]`, `aux_q[32]`, `aux_reply[1]`, `clk[1]`, `clk_mem[1]`, `data[32]`, `dsp_clk[1]`, `offset[12]`, `request[1]`, `reset[1]`, `write[1]` |
| `cons32_audio_endpoint` | output | 124 | `aux_data[32]`, `aux_valid[1]`, `aux_word[20]`, `aux_write[1]`, `error[1]`, `irq[1]`, `left[16]`, `rdata[32]`, `ready[1]`, `refusal[3]`, `right[16]` |
| `cons32_board_sync` | input | 5 | `clk_50[1]`, `cpu_clk[1]`, `disk_active[1]`, `reset_request[1]`, `user_active[1]` |
| `cons32_board_sync` | output | 3 | `board_reset[1]`, `disk_led[1]`, `user_led[1]` |
| `cons32_boot_video` | input | 50 | `cpu_clk[1]`, `data[32]`, `lanes[4]`, `video_clk[1]`, `word_index[11]`, `write_text[1]` |
| `cons32_boot_video` | output | 27 | `de[1]`, `hs[1]`, `rgb[24]`, `vs[1]` |
| `cons32_cache_bank` | input | 24 | `clk[1]`, `data[8]`, `dest[7]`, `lookup[7]`, `write[1]` |
| `cons32_cache_bank` | output | 8 | `q[8]` |
| `cons32_cache_bank` | input | 34 | `clk[1]`, `data[20]`, `dest[6]`, `lookup[6]`, `write[1]` |
| `cons32_cache_bank` | output | 20 | `q[20]` |
| `cons32_cache_bank` | input | 65 | `clk[1]`, `data[45]`, `dest[9]`, `lookup[9]`, `write[1]` |
| `cons32_cache_bank` | output | 45 | `q[45]` |
| `cons32_cache_bank` | input | 62 | `clk[1]`, `data[46]`, `dest[7]`, `lookup[7]`, `write[1]` |
| `cons32_cache_bank` | output | 46 | `q[46]` |
| `cons32_compact_seq` | input | 76 | `advance[1]`, `bus_fault[1]`, `clk[1]`, `complete[1]`, `data_in[32]`, `reg_data[32]`, `reg_read[1]`, `reg_write[1]`, `regno[5]`, `reset[1]` |
| `cons32_compact_seq` | output | 103 | `address[32]`, `burst[1]`, `command[2]`, `event_irq[1]`, `readback[32]`, `refusal[3]`, `write_data[32]` |
| `cons32_context` | input | 250 | `address[32]`, `clk[1]`, `clocks[64]`, `ctx_write[1]`, `explicit_reply[1]`, `fetch_fault_address[32]`, `fetch_fault_pc[32]`, `fetch_memory_fault[1]`, `ir_address[32]`, `read_clock_lo[1]`, `reason[8]`, `refused[1]`, `reset[1]`, `retire[1]`, `selector[8]`, `store[1]`, `value[32]`, `vector_memory[1]` |
| `cons32_context` | output | 289 | `clock_high_latch[32]`, `ctx_value[32]`, `fault_address[32]`, `fault_cause[32]`, `fault_control[1]`, `fault_count[32]`, `fault_first[32]`, `fault_kind[32]`, `fault_pc[32]`, `fault_reply[32]` |
| `cons32_cp` | input | 103 | `blit_done[1]`, `blit_error[1]`, `blit_ready[1]`, `cancel[1]`, `cfg_ready[1]`, `clk[1]`, `commit[1]`, `front[1]`, `group_done[1]`, `group_error[1]`, `group_ready[1]`, `host_be[4]`, `host_commit[1]`, `host_data[32]`, `host_index[13]`, `host_req[1]`, `issue_hold[1]`, `job[1]`, `permit[1]`, `replay[1]`, `reset[1]`, `retire_ready[1]`, `row_data[32]`, `row_done[1]`, `row_error[1]`, `row_ready[1]` |
| `cons32_cp` | output | 216 | `blit_data[32]`, `blit_valid[1]`, `cfg_addr[9]`, `cfg_data[32]`, `cfg_valid[1]`, `complete[1]`, `copying[1]`, `events[34]`, `failed[1]`, `group_mask[4]`, `group_valid[1]`, `group_word[14]`, `group_x[8]`, `group_y[12]`, `host_q[32]`, `host_ready[1]`, `initialized[1]`, `last_pc[4]`, `row_addr[24]`, `row_managed[1]`, `row_valid[1]`, `running[1]` |
| `cons32_cpu` | input | 359 | `bus_error[1]`, `bus_extra[96]`, `bus_mask[4]`, `bus_rdata[32]`, `bus_ready[1]`, `bus_refused[1]`, `clk[1]`, `control_we[1]`, `deny_own[1]`, `deny_prefetch[1]`, `dispatch_we[1]`, `edge_time[64]`, `external_addr[32]`, `external_length[32]`, `external_write[1]`, `host_hold[1]`, `irq[1]`, `probe[1]`, `probe_clean[1]`, `program_addr[12]`, `program_data[64]`, `refusal_reason[8]`, `reset[1]`, `snoop_line[1]` |
| `cons32_cpu` | output | 291 | `bus_addr[32]`, `bus_command[2]`, `bus_lanes[4]`, `bus_waited[32]`, `bus_wdata[32]`, `cache_dirty[1]`, `continue_fetch[1]`, `event_code[2]`, `next_busy[1]`, `next_edge[32]`, `phase[3]`, `probe_data[128]`, `probe_dirty[1]`, `probe_mask[4]`, `probe_tag[14]`, `program_accepted[1]`, `stopping[1]` |
| `cons32_cpu_bus` | input | 154 | `address[32]`, `allow_prefetch[1]`, `bus_error[1]`, `bus_refused[1]`, `cancel_prefetch[1]`, `clk[1]`, `evict[1]`, `fault_control[1]`, `halt_bus[1]`, `host_hold[1]`, `m_data[32]`, `mem[3]`, `prefetch_addr[32]`, `ready[1]`, `refusal_reason[8]`, `reset[1]`, `rpush[1]`, `start_own[1]`, `start_walk[1]`, `walk_addr[32]`, `want_prefetch[1]` |
| `cons32_cpu_bus` | output | 112 | `addr[32]`, `busy_next[1]`, `command[2]`, `data[32]`, `explicit_reply[1]`, `failed[1]`, `fetching[1]`, `free_after_sample[1]`, `lanes[4]`, `own_done[1]`, `prefetch_done[1]`, `refused[1]`, `waited[32]`, `walk_done[1]`, `walking[1]` |
| `cons32_csc` | input | 568 | `boot_addr[32]`, `boot_lanes[4]`, `boot_req[1]`, `boot_rom_upload[1]`, `boot_wdata[32]`, `clk_c[1]`, `cold[1]`, `cpu_addr[32]`, `cpu_cmd[2]`, `cpu_dirty[1]`, `cpu_lanes[4]`, `cpu_probe_data[128]`, `cpu_probe_dirty[1]`, `cpu_probe_mask[4]`, `cpu_probe_tag[14]`, `cpu_run[1]`, `cpu_snoop_ready[1]`, `cpu_wdata[32]`, `disk_aux_irq3[1]`, `gfx_aux_initialized[1]`, `gfx_aux_irq10[1]`, `gfx_aux_irq6[1]`, `gfx_aux_irq9[1]`, `guest_reset[1]`, `mem_done[1]`, `mem_extra_rdata[96]`, `mem_fault[1]`, `mem_initialized[1]`, `mem_rdata[32]`, `slot0_rdata[32]`, `slot0_status[2]`, `slot1_rdata[32]`, `slot1_status[2]`, `slot2_rdata[32]`, `slot2_status[2]`, `slot3_rdata[32]`, `slot3_status[2]`, `snd_aux_irq5[1]`, `sup_quiesce[1]`, `sys_aux_irq[1]` |
| `cons32_csc` | output | 412 | `boot_done[1]`, `boot_fault[1]`, `cpu_done[1]`, `cpu_extra_rdata[96]`, `cpu_fault[1]`, `cpu_grant[1]`, `cpu_irq[1]`, `cpu_line_mask[4]`, `cpu_probe[1]`, `cpu_probe_clean[1]`, `cpu_rdata[32]`, `cpu_reason[3]`, `cpu_snoop_addr[32]`, `cpu_snoop_line[1]`, `cpu_snoop_valid[1]`, `disk_aux_advance[1]`, `mem_addr[32]`, `mem_burst[1]`, `mem_extra_wdata[96]`, `mem_lanes[4]`, `mem_req[1]`, `mem_rom_upload[1]`, `mem_wdata[32]`, `mem_write[1]`, `mmio_addr[16]`, `mmio_lanes[4]`, `mmio_wdata[32]`, `mmio_write[1]`, `slot0_sel[1]`, `slot1_sel[1]`, `slot2_sel[1]`, `slot3_sel[1]`, `sup_quiesced[1]`, `sup_start_ready[1]`, `sys_aux_advance[1]`, `sys_aux_events[6]` |
| `cons32_csc_cpu` | input | 320 | `boot_hold[1]`, `clk_c[1]`, `control_we[1]`, `cpu_done[1]`, `cpu_extra_rdata[96]`, `cpu_fault[1]`, `cpu_grant[1]`, `cpu_irq[1]`, `cpu_line_mask[4]`, `cpu_probe[1]`, `cpu_probe_clean[1]`, `cpu_rdata[32]`, `cpu_reason[3]`, `cpu_snoop_addr[32]`, `cpu_snoop_line[1]`, `cpu_snoop_valid[1]`, `dispatch_we[1]`, `edge_time[64]`, `guest_reset[1]`, `program_addr[12]`, `program_data[64]` |
| `cons32_csc_cpu` | output | 224 | `cpu_addr[32]`, `cpu_cmd[2]`, `cpu_dirty[1]`, `cpu_lanes[4]`, `cpu_probe_data[128]`, `cpu_probe_dirty[1]`, `cpu_probe_mask[4]`, `cpu_probe_tag[14]`, `cpu_run[1]`, `cpu_snoop_ready[1]`, `cpu_wdata[32]`, `phase[3]`, `program_accepted[1]` |
| `cons32_csc_decode` | input | 39 | `a[32]`, `from_list[1]`, `lanes[4]`, `malformed[1]`, `write[1]` |
| `cons32_csc_decode` | output | 23 | `reason[3]`, `target[4]`, `word[16]` |
| `cons32_csc_disk` | input | 167 | `ack[10]`, `buffer_addr[8]`, `buffer_data[16]`, `buffer_wr[1]`, `clk_c[1]`, `disk_aux_advance[1]`, `guest_reset[1]`, `image_bytes[64]`, `mmio_addr[16]`, `mmio_lanes[4]`, `mmio_wdata[32]`, `mmio_write[1]`, `mount[10]`, `readonly_image[1]`, `slot2_sel[1]` |
| `cons32_csc_disk` | output | 103 | `buffer_q[16]`, `disk_aux_irq3[1]`, `sd_lba[32]`, `sd_rd[10]`, `sd_wr[10]`, `slot2_rdata[32]`, `slot2_status[2]` |
| `cons32_csc_graphics` | input | 126 | `clk_c[1]`, `clk_g[1]`, `cold[1]`, `ddram_rev[66]`, `guest_reset[1]`, `mmio_addr[16]`, `mmio_lanes[4]`, `mmio_wdata[32]`, `mmio_write[1]`, `scaler_rev[2]`, `slot0_sel[1]` |
| `cons32_csc_graphics` | output | 227 | `ddram_fwd[112]`, `gfx_aux_initialized[1]`, `gfx_aux_irq10[1]`, `gfx_aux_irq6[1]`, `gfx_aux_irq9[1]`, `scaler_fwd[77]`, `slot0_rdata[32]`, `slot0_status[2]` |
| `cons32_csc_reply` | input | 39 | `clk[1]`, `complete[1]`, `data[32]`, `fault[1]`, `reason[3]`, `reset[1]` |
| `cons32_csc_reply` | output | 34 | `rdata[32]`, `status[2]` |
| `cons32_csc_sound` | input | 92 | `clk_c[1]`, `clk_g[1]`, `clk_m[1]`, `guest_reset[1]`, `mmio_addr[16]`, `mmio_lanes[4]`, `mmio_wdata[32]`, `mmio_write[1]`, `pcm_accept[1]`, `pcm_rdata[32]`, `pcm_reply[1]`, `slot1_sel[1]` |
| `cons32_csc_sound` | output | 121 | `left[16]`, `pcm_valid[1]`, `pcm_wdata[32]`, `pcm_word[20]`, `pcm_write[1]`, `right[16]`, `slot1_rdata[32]`, `slot1_status[2]`, `snd_aux_irq5[1]` |
| `cons32_csc_system` | input | 97 | `clk_c[1]`, `event_word[32]`, `guest_reset[1]`, `mmio_addr[16]`, `mmio_lanes[4]`, `mmio_wdata[32]`, `mmio_write[1]`, `push[1]`, `slot3_sel[1]`, `sys_aux_advance[1]`, `sys_aux_events[6]`, `video_clk[1]` |
| `cons32_csc_system` | output | 127 | `de[1]`, `edge_time[64]`, `hs[1]`, `rgb[24]`, `slot3_rdata[32]`, `slot3_status[2]`, `sys_aux_irq[1]`, `text_selected[1]`, `vs[1]` |
| `cons32_data_path` | input | 350 | `available_now[1]`, `bus_addr[32]`, `bus_command[2]`, `bus_done[1]`, `bus_extra[96]`, `bus_lanes[4]`, `bus_mask[4]`, `bus_rdata[32]`, `bus_wdata[32]`, `clk[1]`, `data_pa[32]`, `effective[32]`, `evicting[1]`, `external_addr[32]`, `external_write[1]`, `failed[1]`, `fetching[1]`, `mem[3]`, `own_done[1]`, `probe[1]`, `probe_clean[1]`, `refused[1]`, `reset[1]`, `retire[1]`, `rpop[1]`, `rpush[1]`, `snoop_line[1]`, `source_m[32]`, `walking[1]` |
| `cons32_data_path` | output | 444 | `cache_dirty[1]`, `cached_data[32]`, `data_hit[1]`, `fetch_data[32]`, `local_addr[32]`, `probe_data[128]`, `probe_dirty[1]`, `probe_mask[4]`, `probe_tag[14]`, `refill_data[128]`, `refill_mask[4]`, `replace_dirty[1]`, `response_data[32]`, `response_valid[1]`, `store_hit[1]`, `victim_addr[32]` |
| `cons32_dcache` | input | 103 | `clean[1]`, `clk[1]`, `fill[1]`, `invalidate[1]`, `invalidate_line[1]`, `lookup_addr[32]`, `reset[1]`, `write_addr[32]`, `write_data[32]`, `write_local[1]` |
| `cons32_dcache` | output | 181 | `any_dirty[1]`, `data[32]`, `dirty[1]`, `hit[1]`, `probe_data[128]`, `probe_mask[4]`, `victim_tag[14]` |
| `cons32_disk` | input | 196 | `ack[10]`, `advance[1]`, `buffer_addr[8]`, `buffer_data[16]`, `buffer_wr[1]`, `clk[1]`, `clk_mem[1]`, `cmd[2]`, `data[32]`, `image_bytes[64]`, `lanes[4]`, `list_start[1]`, `list_target[32]`, `mount[10]`, `offset[10]`, `readonly_image[1]`, `reset[1]`, `selected[1]` |
| `cons32_disk` | output | 107 | `buffer_q[16]`, `idle[1]`, `irq_event[1]`, `q[32]`, `read_done[1]`, `read_failed[1]`, `refusal[3]`, `sd_lba[32]`, `sd_rd[10]`, `sd_wr[10]` |
| `cons32_disk_host` | input | 103 | `accept[1]`, `ack[10]`, `blocks[32]`, `buffer_addr[8]`, `buffer_wr[1]`, `clk[1]`, `lba[32]`, `mount[10]`, `readonly[1]`, `reset[1]`, `slot[4]`, `start[1]`, `write[1]` |
| `cons32_disk_host` | output | 56 | `bad_reply[1]`, `done[1]`, `receive[1]`, `sd_lba[32]`, `sd_rd[10]`, `sd_wr[10]`, `sending[1]` |
| `cons32_disk_slots` | input | 80 | `clk[1]`, `image_bytes[64]`, `mount[10]`, `readonly_image[1]`, `slot[4]` |
| `cons32_disk_slots` | output | 34 | `blocks[32]`, `loaded[1]`, `readonly[1]` |
| `cons32_dispatch` | input | 49 | `clear[1]`, `clk[1]`, `executing[1]`, `index_sum[13]`, `indexed_op[1]`, `opcode[8]`, `we[1]`, `write_entry[13]`, `write_index[10]` |
| `cons32_dispatch` | output | 26 | `index_used[10]`, `indexed_missing[1]`, `native_missing[1]`, `overflow[1]`, `table_wait[1]`, `target[12]` |
| `cons32_download` | input | 48 | `accepted[1]`, `address[27]`, `clk[1]`, `data[16]`, `download[1]`, `reset[1]`, `wr[1]` |
| `cons32_download` | output | 79 | `control_we[1]`, `dispatch_we[1]`, `loaded[1]`, `program_addr[12]`, `program_data[64]` |
| `cons32_fetch` | input | 445 | `abort_native[1]`, `arriving[1]`, `bus_addr[32]`, `bus_error[1]`, `bus_rdata[32]`, `clk[1]`, `defer_event[1]`, `discard_operand[1]`, `dispatch[1]`, `entering[1]`, `entry_missing[1]`, `external_addr[32]`, `external_length[32]`, `external_write[1]`, `fetching[1]`, `head_pa[32]`, `head_status[3]`, `interrupt_pending[1]`, `leave[1]`, `new_npc[32]`, `refill_data[128]`, `refill_mask[4]`, `reset[1]`, `root_write[1]`, `set_npc[1]`, `sleep[1]`, `snoop[1]`, `snoop_addr[32]`, `snoop_length[32]`, `tail_pa[32]`, `tail_status[3]`, `user_mode[1]` |
| `cons32_fetch` | output | 327 | `admitted[1]`, `bad_slot[1]`, `dispatch_fault[4]`, `dispatch_index[10]`, `dispatch_pc[32]`, `fault_addr[32]`, `fetch_reason[3]`, `flush[1]`, `front[32]`, `ir[8]`, `ir_address[32]`, `native_count[64]`, `native_length[3]`, `native_mode[1]`, `need_head[1]`, `need_tail[1]`, `npc[32]`, `operand[32]`, `operand_valid[1]`, `queued[2]`, `request[1]`, `request_addr[32]`, `take_irq[1]` |
| `cons32_icache` | input | 365 | `admitted[1]`, `arriving[1]`, `bus_addr[32]`, `bus_error[1]`, `clk[1]`, `external_addr[32]`, `external_length[32]`, `external_write[1]`, `flush[1]`, `front[32]`, `next_npc[32]`, `refill_data[128]`, `refill_mask[4]`, `reset[1]`, `snoop[1]`, `snoop_addr[32]`, `tail[32]`, `wide[1]` |
| `cons32_icache` | output | 76 | `dispatch_opcode[8]`, `first[32]`, `first_error[1]`, `queued[2]`, `second[32]`, `second_error[1]` |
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
| `cons32_machine` | input | 265 | `ack[10]`, `buffer_addr[8]`, `buffer_data[16]`, `buffer_wr[1]`, `clk_mem[1]`, `clk_pin[1]`, `cold[1]`, `cpu_clk[1]`, `ddram_rev[66]`, `download[1]`, `event_word[32]`, `file_address[27]`, `file_data[16]`, `gfx_clk[1]`, `image_bytes[64]`, `input_push[1]`, `mount[10]`, `native_dl[1]`, `readonly_image[1]`, `rom_dl[1]`, `scaler_rev[2]`, `video_clk[1]`, `warm[1]`, `wr[1]` |
| `cons32_machine` | output | 342 | `SDRAM_A[13]`, `SDRAM_BA[2]`, `SDRAM_CLK[1]`, `SDRAM_nCAS[1]`, `SDRAM_nCS[1]`, `SDRAM_nRAS[1]`, `SDRAM_nWE[1]`, `audio_left[16]`, `audio_right[16]`, `buffer_q[16]`, `ddram_fwd[112]`, `de[1]`, `file_wait[1]`, `hs[1]`, `initialized[1]`, `loaded[1]`, `phase[3]`, `rgb[24]`, `scaler_fwd[77]`, `sd_lba[32]`, `sd_rd[10]`, `sd_wr[10]`, `vs[1]` |
| `cons32_machine` | inout | 16 | `SDRAM_DQ[16]` |
| `cons32_mmu` | input | 142 | `clk[1]`, `control_value[32]`, `ctrl_write[1]`, `data_access[1]`, `data_va[32]`, `enter[1]`, `front[32]`, `leave[1]`, `need_head[1]`, `need_tail[1]`, `redirect[1]`, `reset[1]`, `root_write[1]`, `storing[1]`, `walk_accept[1]`, `walk_data[32]`, `walk_done[1]`, `walk_error[1]` |
| `cons32_mmu` | output | 172 | `data_pa[32]`, `data_status[3]`, `enabled[1]`, `head_pa[32]`, `head_status[3]`, `root[32]`, `tail_pa[32]`, `tail_status[3]`, `user_mode[1]`, `walk_addr[32]`, `walk_request[1]` |
| `cons32_mul` | input | 67 | `clear[1]`, `clk[1]`, `l[32]`, `m[32]`, `start[1]` |
| `cons32_mul` | output | 65 | `product[64]`, `valid[1]` |
| `cons32_native_loader` | input | 49 | `clk[1]`, `cold[1]`, `download[1]`, `file_address[27]`, `file_data[16]`, `initialized[1]`, `ready[1]`, `wr[1]` |
| `cons32_native_loader` | output | 71 | `address[32]`, `data[32]`, `hold_cpu[1]`, `lanes[4]`, `request[1]`, `stall[1]` |
| `cons32_native_pipe` | input | 115 | `clk[1]`, `first[1]`, `hold[1]`, `ir[8]`, `live[7]`, `nos[32]`, `operand[32]`, `reset[1]`, `tos[32]` |
| `cons32_native_pipe` | output | 38 | `busy[1]`, `commit[1]`, `issued[1]`, `operation[2]`, `pending[1]`, `value[32]` |
| `cons32_operand_file` | input | 75 | `clk[1]`, `depth[32]`, `destination[3]`, `indexed[1]`, `operation[2]`, `read_need[2]`, `reset[1]`, `retire[1]`, `value[32]` |
| `cons32_operand_file` | output | 105 | `deep_value[32]`, `fault[2]`, `live[7]`, `nos[32]`, `tos[32]` |
| `cons32_operand_port` | input | 46 | `clk[1]`, `enable[1]`, `read_addr[6]`, `write_addr[6]`, `write_data[32]` |
| `cons32_operand_port` | output | 32 | `read_data[32]` |
| `cons32_pp` | input | 209 | `active[4]`, `cfg_addr[7]`, `cfg_data[32]`, `cfg_we[1]`, `clk[1]`, `dst[32]`, `group_x[8]`, `last_pc[4]`, `out_ready[1]`, `req_ready[1]`, `reset[1]`, `row_y[12]`, `rsp_data[64]`, `rsp_fault[1]`, `rsp_present[4]`, `rsp_valid[1]`, `start[1]`, `table_data[32]`, `texture_mode[1]`, `vector_mode[1]` |
| `cons32_pp` | output | 179 | `idle[1]`, `out_data[32]`, `out_fault[1]`, `out_mask[4]`, `out_valid[1]`, `req_kind[2]`, `req_mask[4]`, `req_offset[96]`, `req_slot[3]`, `req_valid[1]`, `table_index[34]` |
| `cons32_predict` | input | 119 | `clear_stack[1]`, `clk[1]`, `opcode[8]`, `pc[32]`, `reset[1]`, `resolve[1]`, `resolved_opcode[8]`, `resolved_pc[32]`, `resolved_wide[1]`, `taken[1]`, `target[32]`, `wide[1]` |
| `cons32_predict` | output | 32 | `next_pc[32]` |
| `cons32_psx96` | input | 165 | `address[27]`, `clk[1]`, `clk_pin[1]`, `data[128]`, `init[1]`, `lanes[4]`, `line[1]`, `valid[1]`, `writing[1]` |
| `cons32_psx96` | output | 151 | `SDRAM_A[13]`, `SDRAM_BA[2]`, `SDRAM_CLK[1]`, `SDRAM_nCAS[1]`, `SDRAM_nCS[1]`, `SDRAM_nRAS[1]`, `SDRAM_nWE[1]`, `accept[1]`, `idle[1]`, `read_valid[1]`, `result[128]` |
| `cons32_psx96` | inout | 16 | `SDRAM_DQ[16]` |
| `cons32_psx_port` | input | 229 | `address[32]`, `age[2]`, `aux_data[32]`, `aux_valid[1]`, `aux_word[20]`, `aux_write[1]`, `burst[1]`, `clk_mem[1]`, `clk_pin[1]`, `command[2]`, `cpu_clk[1]`, `cpu_reset[1]`, `extra_wdata[96]`, `lanes[4]`, `power_reset[1]`, `rom_upload[1]`, `wdata[32]` |
| `cons32_psx_port` | output | 185 | `SDRAM_A[13]`, `SDRAM_BA[2]`, `SDRAM_CLK[1]`, `SDRAM_nCAS[1]`, `SDRAM_nCS[1]`, `SDRAM_nRAS[1]`, `SDRAM_nWE[1]`, `aux_accept[1]`, `aux_q[32]`, `aux_reply[1]`, `error[1]`, `extra_rdata[96]`, `initialized[1]`, `rdata[32]`, `ready[1]` |
| `cons32_psx_port` | inout | 16 | `SDRAM_DQ[16]` |
| `cons32_radix4` | input | 71 | `clear[1]`, `clk[1]`, `modulo[1]`, `signed_mode[1]`, `start[1]`, `tag[2]`, `x[32]`, `y[32]` |
| `cons32_radix4` | output | 36 | `busy[1]`, `done[1]`, `result_tag[2]`, `value[32]` |
| `cons32_ram_bus` | input | 78 | `address[32]`, `age[2]`, `command[2]`, `cpu_clk[1]`, `external_age[1]`, `hold[1]`, `initialized[1]`, `lanes[4]`, `memory_data[32]`, `reset[1]`, `rom_upload[1]` |
| `cons32_ram_bus` | output | 36 | `error[1]`, `finish_write[1]`, `rdata[32]`, `ready[1]`, `start_read[1]` |
| `cons32_sector_buffer` | input | 74 | `clk[1]`, `clk_mem[1]`, `cpu_addr[7]`, `cpu_data[32]`, `cpu_write[1]`, `host_addr[8]`, `host_data[16]`, `host_sending[1]`, `host_write[1]`, `lanes[4]`, `publish[1]`, `reset[1]` |
| `cons32_sector_buffer` | output | 48 | `cpu_q[32]`, `host_q[16]` |
| `cons32_single_dma` | input | 74 | `clear_progress[1]`, `clk[1]`, `desc_base[30]`, `descriptor[8]`, `dispatch[1]`, `rdata[32]`, `step[1]` |
| `cons32_single_dma` | output | 104 | `base_word[30]`, `burst[1]`, `burst_dst[32]`, `last_write[1]`, `offset[19]`, `progress[19]`, `read_payload[1]`, `write_payload[1]` |
| `cons32_split_exec` | input | 131 | `clk[1]`, `dst[6]`, `flush[1]`, `imm[32]`, `in_valid[1]`, `lhs[6]`, `live[7]`, `nos[32]`, `op[5]`, `out_ready[1]`, `reset[1]`, `rhs[6]`, `tos[32]` |
| `cons32_split_exec` | output | 48 | `empty[1]`, `in_ready[1]`, `out_dst[6]`, `out_fault[4]`, `out_flags[3]`, `out_valid[1]`, `out_value[32]` |
| `cons32_split_mul` | input | 71 | `clear[1]`, `clk[1]`, `mode[2]`, `start[1]`, `tag[2]`, `x[32]`, `y[32]` |
| `cons32_split_mul` | output | 35 | `done[1]`, `result_tag[2]`, `value[32]` |
| `cons32_synth` | input | 81 | `accept[1]`, `clk[1]`, `data[32]`, `offset[12]`, `reset[1]`, `shape_word[32]`, `tick[1]`, `writing[1]` |
| `cons32_synth` | output | 101 | `left[22]`, `q[32]`, `refusal[3]`, `right[22]`, `send[22]` |
| `cons32_text_rows` | input | 51 | `clk[1]`, `clk_mem[1]`, `data[32]`, `index[11]`, `lanes[4]`, `reset[1]`, `wr[1]` |
| `cons32_text_rows` | output | 32 | `q[32]` |
| `cons32_timer` | input | 37 | `acknowledge[1]`, `advance[1]`, `clk[1]`, `data[32]`, `reset[1]`, `write_period[1]` |
| `cons32_timer` | output | 66 | `expiry[1]`, `pending[1]`, `period[32]`, `remaining[32]` |
| `cons32_video_port` | input | 142 | `address[32]`, `clk[1]`, `command[2]`, `cpu_clk[1]`, `ddram_rev[66]`, `lanes[4]`, `machine_reset[1]`, `power_reset[1]`, `scaler_rev[2]`, `wdata[32]` |
| `cons32_video_port` | output | 231 | `ddram_fwd[112]`, `fault[1]`, `initialized[1]`, `irq10[1]`, `irq6[1]`, `irq9[1]`, `rdata[32]`, `ready[1]`, `reason[3]`, `scaler_fwd[77]`, `selected[1]` |
| `cons32_word_valid` | input | 64 | `word[64]` |
| `cons32_word_valid` | output | 1 | `valid[1]` |
| `cp_score` | input | 22 | `band[1]`, `blit_done[1]`, `blit_error[1]`, `blit_take[1]`, `clear[1]`, `clk[1]`, `dst[3]`, `group_done[1]`, `group_error[1]`, `group_take[1]`, `managed[1]`, `reset[1]`, `row_done[1]`, `row_error[1]`, `row_managed[1]`, `row_take[1]`, `source_used[1]`, `src[3]` |
| `cp_score` | output | 6 | `blit_ok[1]`, `broken[1]`, `group_ok[1]`, `pp_free[1]`, `quiet[1]`, `row_ok[1]` |
| `cp_store` | input | 81 | `active[1]`, `clk[1]`, `ea[13]`, `host_be[4]`, `host_commit[1]`, `host_data[32]`, `host_index[13]`, `host_req[1]`, `reset[1]`, `swap[1]`, `va[13]` |
| `cp_store` | output | 99 | `copying[1]`, `eq[32]`, `host_q[32]`, `host_ready[1]`, `initialized[1]`, `vq[32]` |
| `cp_transfer` | input | 97 | `beat[3]`, `clk[1]`, `front[1]`, `load[1]`, `load_d[1]`, `load_s[1]`, `number[4]`, `op[3]`, `pages[48]`, `q[32]`, `reset[1]`, `start[1]` |
| `cp_transfer` | output | 55 | `done[1]`, `dst[3]`, `error[4]`, `omit[1]`, `slot_d[5]`, `slot_s[5]`, `source_used[1]`, `src[3]`, `word_out[32]` |
| `cp_walk` | input | 80 | `blit_done[1]`, `blit_error[1]`, `blit_ready[1]`, `cfg_ready[1]`, `clk[1]`, `front[1]`, `group_done[1]`, `group_error[1]`, `group_ready[1]`, `hold[1]`, `job[1]`, `launch[1]`, `q[32]`, `reset[1]`, `row_data[32]`, `row_done[1]`, `row_error[1]`, `row_ready[1]` |
| `cp_walk` | output | 207 | `address[13]`, `blit_data[32]`, `blit_valid[1]`, `cfg_addr[9]`, `cfg_data[32]`, `cfg_valid[1]`, `done[1]`, `events[34]`, `failed[1]`, `group_mask[4]`, `group_valid[1]`, `group_word[14]`, `group_x[8]`, `group_y[12]`, `index[10]`, `last_pc[4]`, `reason[4]`, `row_addr[24]`, `row_managed[1]`, `row_valid[1]` |
| `gus12` | input | 147 | `clk[1]`, `data[32]`, `done[1]`, `offset[12]`, `q[32]`, `request[1]`, `reset[1]`, `synth_l[22]`, `synth_r[22]`, `synth_send[22]`, `write[1]` |
| `gus12` | output | 122 | `error[1]`, `irq[1]`, `left[16]`, `rdata[32]`, `ready[1]`, `right[16]`, `store[1]`, `tick[1]`, `valid[1]`, `wdata[32]`, `word_addr[20]` |
| `gus_device` | input | 149 | `aux_accept[1]`, `aux_q[32]`, `aux_reply[1]`, `clk[1]`, `clk_mem[1]`, `data[32]`, `offset[12]`, `request[1]`, `reset[1]`, `synth_l[22]`, `synth_r[22]`, `synth_send[22]`, `write[1]` |
| `gus_device` | output | 122 | `aux_data[32]`, `aux_valid[1]`, `aux_word[20]`, `aux_write[1]`, `error[1]`, `irq[1]`, `left[16]`, `rdata[32]`, `ready[1]`, `right[16]`, `tick[1]` |
| `gus_mix` | input | 170 | `clk[1]`, `cutoff[11]`, `feed[1]`, `filtered[1]`, `finish[1]`, `fraction[16]`, `master[16]`, `mode[3]`, `neighbour[16]`, `pan[8]`, `point[16]`, `reset[1]`, `resonance[4]`, `start[1]`, `synth_l[22]`, `synth_r[22]`, `synth_send[22]`, `volume[8]` |
| `gus_mix` | output | 33 | `busy[1]`, `left[16]`, `right[16]` |
| `gus_port` | input | 91 | `aux_accept[1]`, `aux_q[32]`, `aux_reply[1]`, `clk[1]`, `clk_mem[1]`, `reset[1]`, `store[1]`, `valid[1]`, `wdata[32]`, `word_addr[20]` |
| `gus_port` | output | 87 | `aux_data[32]`, `aux_valid[1]`, `aux_word[20]`, `aux_write[1]`, `done[1]`, `q[32]` |
| `linear_display` | input | 130 | `apply_fwd[1]`, `blank_fwd[1]`, `clk[1]`, `colour_rev[1]`, `compose_bus_fwd[2]`, `enabled_fwd[1]`, `host_fwd[19]`, `indexed_rev[10]`, `moves_rev[33]`, `reset[1]`, `scan_fwd[3]`, `view_fwd[25]`, `write_data_fwd[32]` |
| `linear_display` | output | 116 | `colour_fwd[10]`, `compose_bus_rev_data[32]`, `compose_bus_rev_initialized[1]`, `indexed_fwd[21]`, `moves_fwd[2]`, `picture_fwd[3]`, `scan_begin_fwd[4]`, `state_word_fwd[43]` |
| `pp_banks` | input | 59 | `address[8]`, `clk[1]`, `data[32]`, `read_a[8]`, `read_b[8]`, `read_en[1]`, `write[1]` |
| `pp_banks` | output | 64 | `qa[32]`, `qb[32]` |
| `pp_issue_port` | input | 58 | `clk[1]`, `config_window[1]`, `consume[1]`, `decode[8]`, `issue[45]`, `reset[1]`, `stop[1]` |
| `pp_issue_port` | output | 54 | `credit[1]`, `decoded[8]`, `head[45]` |
| `risk_bands` | input | 67 | `clk[1]`, `data[32]`, `enable[4]`, `raddr[14]`, `read[1]`, `reset[1]`, `waddr[14]` |
| `risk_bands` | output | 34 | `initialized[1]`, `valid[1]`, `value[32]` |
| `risk_mapram` | input | 138 | `clk[1]`, `rd_addr[52]`, `rd_mask[4]`, `rd_valid[1]`, `reset[1]`, `wr_data[64]`, `wr_mask[4]`, `wr_row[11]` |
| `risk_mapram` | output | 67 | `initialized[1]`, `rd_data[64]`, `rd_done[1]`, `rd_ready[1]` |
| `stream_copper` | input | 58 | `apply_fwd[1]`, `clk[1]`, `copper_bus_fwd_commit_io[1]`, `copper_bus_fwd_request[1]`, `host_fwd[19]`, `moves_fwd[2]`, `reset[1]`, `write_data_fwd[32]` |
| `stream_copper` | output | 68 | `copper_bus_rev_data[32]`, `copper_bus_rev_initialized[1]`, `copper_bus_rev_locked[1]`, `enabled_fwd[1]`, `moves_rev[33]` |
| `v2_review` | input | 142 | `clk[1]`, `ddram_rev[66]`, `guest_fwd[70]`, `reset[1]`, `scaler_rev[2]`, `timebase_fwd[2]` |
| `v2_review` | output | 231 | `ddram_fwd[112]`, `guest_rev[38]`, `scaler_fwd[77]`, `timebase_rev[4]` |
| `vr_blitter` | input | 150 | `clk[1]`, `issue_fwd[45]`, `local_copy_rev[35]`, `read_data_fwd[64]`, `reset[1]`, `transfer_rev[4]` |
| `vr_blitter` | output | 150 | `copy_fwd[3]`, `local_copy_fwd[53]`, `transfer_fwd[94]` |
| `vr_control` | input | 314 | `clk[1]`, `compose_bus_rev_data[32]`, `compose_bus_rev_initialized[1]`, `copper_bus_rev_data[32]`, `copper_bus_rev_initialized[1]`, `copper_bus_rev_locked[1]`, `dispatch_rev[3]`, `download_rev[35]`, `editing_rev_copying[1]`, `editing_rev_data[32]`, `editing_rev_initialized[1]`, `editing_rev_ready[1]`, `guest_fwd[70]`, `palette_bus_rev[34]`, `picture_fwd[3]`, `protection_fwd[24]`, `reset[1]`, `scrub_fwd[1]`, `startup_fwd[1]`, `timebase_fwd[2]`, `upload_rev[3]`, `validation_fwd[34]` |
| `vr_control` | output | 246 | `apply_fwd[1]`, `blank_fwd[1]`, `compose_bus_fwd[2]`, `copper_bus_fwd_commit_io[1]`, `copper_bus_fwd_request[1]`, `dispatch_fwd[8]`, `download_busy[1]`, `download_fwd[101]`, `editing_fwd[2]`, `engine_reset[1]`, `guest_rev[38]`, `host_fwd[19]`, `palette_bus_fwd[5]`, `protection_rev[1]`, `scan_reset[1]`, `timebase_rev[4]`, `upload_fwd[2]`, `view_fwd[25]`, `write_data_fwd[32]` |
| `vr_cp` | input | 101 | `clk[1]`, `copy_fwd[3]`, `dispatch_fwd[8]`, `editing_fwd[2]`, `host_fwd[19]`, `reset[1]`, `shade_fwd[35]`, `write_data_fwd[32]` |
| `vr_cp` | output | 117 | `dispatch_rev[3]`, `editing_rev_copying[1]`, `editing_rev_data[32]`, `editing_rev_initialized[1]`, `editing_rev_ready[1]`, `issue_fwd[45]`, `validation_fwd[34]` |
| `vr_ddr_bridge` | input | 165 | `backend_fwd[97]`, `clk[1]`, `ddram_rev[66]`, `reset[1]` |
| `vr_ddr_bridge` | output | 181 | `backend_rev[68]`, `ddram_fwd[112]`, `startup_fwd[1]` |
| `vr_drain` | input | 39 | `clk[1]`, `draining_rev_fault[1]`, `draining_rev_take[1]`, `draining_rev_visible[1]`, `reset[1]`, `upload_fwd[2]`, `write_data_fwd[32]` |
| `vr_drain` | output | 58 | `draining_fwd[55]`, `upload_rev[3]` |
| `vr_fabric` | input | 322 | `backend_rev[68]`, `clk[1]`, `draining_fwd[55]`, `fill_fwd[18]`, `protection_rev[1]`, `reset[1]`, `transfer_fwd[94]`, `video_fwd[84]` |
| `vr_fabric` | output | 218 | `backend_fwd[97]`, `cache_fwd[18]`, `draining_rev_fault[1]`, `draining_rev_take[1]`, `draining_rev_visible[1]`, `fill_rev[4]`, `protection_fwd[24]`, `read_data_fwd[64]`, `transfer_rev[4]`, `video_rev[4]` |
| `vr_palette` | input | 152 | `apply_fwd[1]`, `blank_fwd[1]`, `clk[1]`, `colour_fwd[10]`, `enabled_fwd[1]`, `host_fwd[19]`, `load_data[32]`, `load_valid[1]`, `palette_bus_fwd[5]`, `reset[1]`, `rgb_rev[1]`, `scan_begin_fwd[4]`, `state_word_fwd[43]`, `write_data_fwd[32]` |
| `vr_palette` | output | 60 | `colour_rev[1]`, `palette_bus_rev[34]`, `rgb_fwd[25]` |
| `vr_pp` | input | 149 | `clk[1]`, `demand_rev[35]`, `issue_fwd[45]`, `local_rev[67]`, `reset[1]` |
| `vr_pp` | output | 207 | `demand_fwd[101]`, `local_fwd[71]`, `shade_fwd[35]` |
| `vr_refill` | input | 343 | `cache_fwd[18]`, `clk[1]`, `demand_fwd[101]`, `fill_rev[4]`, `rd_addr[64]`, `rd_mask[4]`, `rd_valid[1]`, `read_data_fwd[64]`, `reset[1]`, `wr_data[64]`, `wr_mask[8]`, `wr_row[13]` |
| `vr_refill` | output | 88 | `demand_rev[35]`, `fill_fwd[18]`, `initialized[1]`, `rd_data[32]`, `rd_done[1]`, `rd_ready[1]` |
| `vr_scanout` | input | 147 | `clk[1]`, `indexed_fwd[21]`, `read_data_fwd[64]`, `reset[1]`, `rgb_fwd[25]`, `scaler_rev[2]`, `scan_begin_fwd[4]`, `video_rev[4]`, `view_fwd[25]` |
| `vr_scanout` | output | 175 | `indexed_rev[10]`, `rgb_rev[1]`, `scaler_fwd[77]`, `scan_fwd[3]`, `video_fwd[84]` |
| `vr_scratch` | input | 313 | `cache_fwd[18]`, `clk[1]`, `demand_fwd[101]`, `fill_rev[4]`, `local_copy_fwd[53]`, `local_fwd[71]`, `read_data_fwd[64]`, `reset[1]` |
| `vr_scratch` | output | 156 | `demand_rev[35]`, `fill_fwd[18]`, `local_copy_rev[35]`, `local_rev[67]`, `scrub_fwd[1]` |
