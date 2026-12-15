# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
create_clock -name synth_clk -period 15.625 [get_ports clk]
derive_clock_uncertainty
set ins [remove_from_collection [all_inputs] [get_ports clk]]
set_input_delay -clock synth_clk -max 1.000 $ins
set_input_delay -clock synth_clk -min 0.000 $ins
set_output_delay -clock synth_clk -max 1.000 [all_outputs]
set_output_delay -clock synth_clk -min 0.000 [all_outputs]
