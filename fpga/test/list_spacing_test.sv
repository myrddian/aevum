// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
module list_spacing_test;
	logic [31:0] clocks, samples, previous_target, target;
	logic [17:0] phase;
	logic previous_sample, next_sample, expected;
	wire overlap;
	cons32_list_spacing spacing (.*);
	initial begin
		string path;
		int fd, checks;
		if (!$value$plusargs("trace=%s",path)) $fatal(1,"missing spacing vectors");
		fd=$fopen(path,"r");
		if (!fd) $fatal(1,"missing oracle");
		while ($fscanf(fd,"%h %h %h %h %h %h %h %h",clocks,samples,phase,previous_target,target,
		               previous_sample,next_sample,expected)==8) begin
			#1;
			if (overlap !== expected) $fatal(1,"spacing vector %0d phase %d",checks,phase);
			checks++;
		end
		if (checks<40000) $fatal(1,"short trace");
		$display("%0d mixed-clock reservation comparisons match C",checks);
	end
endmodule
