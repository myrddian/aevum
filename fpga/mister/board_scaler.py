# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Adapt the build copy of the pinned MiSTer scaler without changing pixel latency."""
import hashlib

SCALER_SHA256 = "b460748da9c97fdb0efa5949ba55437eb7778112b3d683c39649427ea1a893af"


def pipeline_scaler(path):
    source = path.read_bytes().replace(b"\r\n", b"\n")
    if hashlib.sha256(source).hexdigest() != SCALER_SHA256:
        raise ValueError("Unexpected MiSTer scaler revision, check the clock and arithmetic stages")
    text = source.decode()

    def replace(before, after, count=1):
        nonlocal text
        if text.count(before) != count:
            raise ValueError(f"Unexpected MiSTer scaler expression {before}")
        text = text.replace(before, after)

    replace("SIGNAL i_reset_na : std_logic;", "SIGNAL i_reset_meta, i_reset_na : std_logic := '0';")
    replace("i_reset_na<='0'   WHEN reset_na='0' ELSE '1' WHEN rising_edge(i_clk);",
            "i_reset_meta<='0' WHEN reset_na='0' ELSE '1' WHEN rising_edge(i_clk);\n"
            "\ti_reset_na<='0' WHEN reset_na='0' ELSE i_reset_meta WHEN rising_edge(i_clk);")

    # Use the two existing adaptive-filter registers. Keep vertical priority.
    replace("SIGNAL o_poly_lum, o_poly_lum1", "SIGNAL o_lum_rg, o_lum_b, o_poly_lum1")
    start = text.index("\tFUNCTION poly_lum(")
    end = text.index("\tEND FUNCTION;", start) + len("\tEND FUNCTION;")
    text = text[:start] + """\tFUNCTION max_byte(a,b : unsigned(7 DOWNTO 0)) RETURN unsigned IS
\tBEGIN
\t\tIF a > b THEN RETURN a; END IF;
\t\tRETURN b;
\tEND FUNCTION;""" + text[end:]
    for pixel in ("o_v_lum_pix", "o_h_lum_pix"):
        replace(f"o_poly_lum<=poly_lum({pixel});",
                f"o_lum_rg<=max_byte({pixel}.r,{pixel}.g);\n\t\t\t\to_lum_b<={pixel}.b;")
    replace("o_poly_lum1<=o_poly_lum;", "o_poly_lum1<=max_byte(o_lum_rg,o_lum_b);")

    # Keep signed 19-bit wrap at C10. Saturate at the C11 output mux.
    replace("o_v_poly_pix, o_h_poly_pix, o_h_lum_pix", "o_v_poly_pix, o_h_lum_pix")
    replace("SIGNAL o_h_poly_t,o_h_poly_t2", "SIGNAL h_sum_r,h_sum_g,h_sum_b : unsigned(18 DOWNTO 0);\n"
            "\tSIGNAL o_h_poly_t,o_h_poly_t2")
    sums = [f"h_sum_{c}<=unsigned(o_h_poly_t.{c}0(26 DOWNTO 8)+o_h_poly_t.{c}1(26 DOWNTO 8));"
            for c in "rgb"]
    replace("-- C10 : Sum and bound\n\t\t\to_h_poly_pix<=poly_final(o_h_poly_t);",
            "-- C10 : Sum before the registered output selector\n\t\t\t" + "\n\t\t\t".join(sums))
    replace("o_ldw<=o_h_poly_pix;",
            "o_ldw<=(r=>bound(h_sum_r,15),g=>bound(h_sum_g,15),b=>bound(h_sum_b,15));", 2)
    path.write_bytes(text.encode())
