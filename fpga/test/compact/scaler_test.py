# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Compare the actual MiSTer expressions at their register boundaries using GHDL."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "mister"))
from board_scaler import pipeline_scaler


def part(source, start, stop):
    pos = source.index(start)
    end = source.index(stop, pos) + len(stop)
    return source[pos:end]


def stage(source, label, changed):
    luminance = part(source, "FUNCTION max_byte(" if changed else "FUNCTION poly_lum(", "END FUNCTION;")
    select = part(source, "IF o_v_poly_use_adaptive='1' THEN", "END IF;")
    # Inputs are provided by the common stimulus rather than the surrounding scaler.
    declarations = part(source, "SIGNAL o_v_poly_pix,", ";")
    declarations = declarations.replace("o_h_lum_pix, o_v_lum_pix", "unused_pix")
    lum_regs = part(source, "SIGNAL o_lum_rg," if changed else "SIGNAL o_poly_lum,", ";")
    sums = part(source, "SIGNAL h_sum_r,", ";") if changed else ""
    return f"""
    {label}: block
        {declarations}
        {lum_regs}
        {sums}
        {luminance}
        signal o_wr : unsigned(3 downto 0);
        signal o_ldw : type_pix;
        signal o_wadl, o_a_poly_addr : natural;
    begin
        process(clk)
        begin
            if rising_edge(clk) then
                {select}
                {part(source, "o_poly_lum1<=", ";")}
                {part(source, "-- C10 : Sum", "END CASE;")}
            end if;
        end process;
        {label}_out <= (o_ldw,o_wr,o_wadl,o_poly_lum1,o_a_poly_addr);
    end block;"""


def bench(original, patched):
    template = Path(__file__).with_name("scaler_test.vhd.in").read_text()
    pieces = [
        part(original, "TYPE type_pix IS RECORD", "END RECORD;"),
        part(original, "TYPE type_poly_t IS RECORD", "END RECORD;"),
        part(original, "FUNCTION bound(", "END FUNCTION bound;"),
        part(original, "FUNCTION poly_final(", "END FUNCTION;"),
        part(original, "CONSTANT MASK_NEAREST", "MASK_POLY           : natural :=4;"),
    ]
    reset = part(patched, "i_reset_meta<=", "WHEN rising_edge(i_clk);")
    reset += part(patched, "i_reset_na<=", "WHEN rising_edge(i_clk);")
    blocks = stage(original, "baseline", False) + stage(patched, "candidate", True)
    return template.replace("-- declarations", "\n".join(pieces)).replace("-- stages", reset + blocks)


def main(path):
    ghdl = os.environ.get("GHDL", "ghdl")
    with tempfile.TemporaryDirectory() as folder:
        scaler = Path(folder) / "ascal.vhd"
        scaler.write_bytes(path.read_bytes())
        pipeline_scaler(scaler)
        generated = Path(folder) / "comparison.vhd"
        generated.write_text(bench(path.read_text(), scaler.read_text()))
        for args in (["-a", "--std=08", "-frelaxed", scaler, generated],
                     ["-r", "--std=08", "comparison", "--ieee-asserts=disable", "--assert-level=error"]):
            subprocess.run([ghdl, *args], cwd=folder, check=True)


if __name__ == "__main__":
    main(Path(sys.argv[1]))
