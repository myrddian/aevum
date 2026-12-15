# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Black-box assembler, binary ABI, timing and rejection tests."""
from pathlib import Path
from struct import pack_into, unpack_from
from subprocess import run
from tempfile import TemporaryDirectory
from zlib import crc32
import re
import sys

ROOT = Path(__file__).resolve().parents[3]
EXAMPLES = ROOT / "toolchain/dsp/examples"
CLI = Path(sys.argv[1]).resolve()


def cli(*args, bad=False):
    result = run([CLI, *args], capture_output=True, text=True)
    if result.returncode != (1 if bad else 0):
        raise AssertionError((args, result.returncode, result.stderr))
    if bad:
        assert result.stderr, args
    return result.stdout


def set_crc(raw):
    pack_into("<I", raw, 28, crc32(raw[:28] + raw[32:]))
    return raw


def round_trip(directory, patch):
    text = directory / "round.asm"
    output = directory / "round.dsp"
    cli("check", patch)
    cli("disasm", patch, "-o", text)
    assert cli("disasm", patch) == text.read_text()
    cli("asm", text, "-o", output)
    assert output.read_bytes() == patch.read_bytes()


def example(directory, name, revision, identity, shape, size):
    patch = directory / (name + ".dsp")
    cli("asm", EXAMPLES / (name + ".asm"), "-o", patch)
    raw = patch.read_bytes()
    assert len(raw) == size
    header = unpack_from("<4sHH6I", raw)
    assert header == (b"C32D", revision, revision, identity, shape, 44100, (size - 32) // 4,
                      0, crc32(raw[:28] + raw[32:]))
    assert unpack_from("<3I", raw, 32) == (0x0C800000, 0x09000000, 0x14940000)
    params = 32 + (1024 if revision == 1 else 2048)
    assert unpack_from("<II", raw, params) == (167391, 8192)
    lines = Path(str(patch) + ".map").read_text().splitlines()
    assert lines[1].startswith("0\t32\t") and "VOICE\t0c800000" in lines[1]
    round_trip(directory, patch)
    return patch


def test_examples(directory):
    tone = example(directory, "tone", 1, 0x544F4E01, 0x0308, 4128)
    echo = example(directory, "echo", 2, 0x45434802, 0x88020308, 35872)
    profile = cli("profile", tone, "--schedule")
    assert "issues 36  high-water 36  handoff 0  clocks 36/1280  unused 1244" in profile
    assert "timing-only voice ceiling 32" in profile
    profile = cli("profile", echo, "--schedule")
    assert "issues 76  high-water 76  handoff 16  clocks 92/1280  unused 1188" in profile
    assert "prime 24 ticks" in profile
    rows = [s.split()[:4] for s in profile.split("tick  section id  pc  instruction\n")[1].splitlines()]
    assert rows[0] == ["80", "control", "0", "9"]
    assert rows[8] == ["88", "handoff", "8", "clocks"]
    assert rows[9] == ["96", "voice", "0", "0"]
    assert rows[44] == ["131", "voice", "3", "8"]
    assert rows[46] == ["140", "fx", "0", "17"]
    assert rows[-1] == ["171", "fx", "3", "48"]
    return tone, echo


def test_sid(directory):
    spec = (ROOT / "spec/isa/synth-dsp-v1.md").read_text(encoding="utf-8")
    dump = re.search(r"Program words in PC order.*?\n\n" + "```" + r"text\n(.*?)\n" + "```",
                     spec, re.S)
    code = [int(x, 16) for x in dump.group(1).split()]
    assert len(code) == 152
    image = bytearray(4128)
    pack_into("<4sHH4I", image, 0, b"C32D", 1, 1, 0x53494401, 0x0397, 44100, 1024)
    pack_into("<152I", image, 32, *code)
    for i, value in {0: 4194304, 6: -1, 7: -1, 8: -1, 11: -1, 15: 1, 17: 2097152, 18: 1,
                     19: 1, 20: 16384, 21: 16384}.items():
        pack_into("<I", image, 1056 + 4*i, value & 0xFFFFFF)
    patch = directory / "sid.dsp"
    patch.write_bytes(set_crc(image))
    assert unpack_from("<I", image, 28)[0] == 0x0A5D2378
    round_trip(directory, patch)
    assert "issues 608" in cli("profile", patch)


def test_all_opcodes(directory):
    source = directory / "ops.asm"
    text = """
.version 2
.patch 0xffffffff
.voices 4
.param 255, -8388608
.wave 0, -32768
.wave 8191, 32767
.voice
nop
lit r1,-4194304
param r2,0
load r1,63
store r7,0
add r1,r0,r1
sub r1,r2,r3
and r1,r2,r3
xor r1,r2,r3
shl r1,r2,23
asr r1,r2,0
lt r0,r1
sel r1,r2,r3
clip r1,r2
mul r1,r2,r3
setacc r2,r3
mac r2,r3
getacc r1
table r1,r2
ramp r1,r2,r3,131071
left r6
right r6
send r6
voice r7
or r1,r2,r3
wset r2,r3
wmac r2,r3
wget r1,1
fset 4095
fmac 0
wave r1,r2,15
control r1,63
.fx
dread r1,32767
dwrite r1,0
input r1,1
lit r1,4194303"""
    source.write_bytes(text.replace("\n", "\r\n").encode())
    patch, symbols = directory / "ops.dsp", directory / "ops.map"
    cli("asm", source, "-o", patch, "--map", symbols)
    words = unpack_from("<36I", patch.read_bytes(), 32)
    assert [w >> 26 for w in words[:35]] == list(range(35))
    assert (words[1], words[2], words[20], words[-1]) == (
        0x04C00000, 0x09000000, 0x50600000, 0x04BFFFFF)
    assert len(symbols.read_text().splitlines()) == 37
    round_trip(directory, patch)


def test_boundaries(directory):
    head = ".version 2\n.patch 2\n.voices 8\n.voice\n"
    full = head + "NOP\n"*120 + ".control\n" + "NOP\n"*120 + ".fx\n" + "NOP\n"*184
    source, patch = directory / "max.asm", directory / "max.dsp"
    source.write_text(full)
    cli("asm", source, "-o", patch)
    text = cli("profile", patch, "--schedule")
    assert "shape 0xae1e0777" in text
    assert "issues 1264  high-water 1264  handoff 16  clocks 1280/1280  unused 0" in text
    assert text.splitlines()[-1].split() == ["1359", "fx", "3", "423", "NOP"]
    # Distinct global lanes have independent accumulator widths.
    source.write_text(head + "NOP\n.control\nSETACC R0,R0\nWSET R0,R0\nNOP\nNOP\n"
                      "GETACC R1\nWGET R1,0\nNOP\nNOP\n")
    cli("asm", source, "-o", patch)
    round_trip(directory, patch)
    source.write_text(head.replace("8", "4") + "NOP\n"*128 + ".fx\n" + "NOP\n"*384)
    cli("asm", source, "-o", patch)
    round_trip(directory, patch)
    before = patch.read_bytes()
    for bad in (full + "NOP\n"*4, full.replace("8\n.voice", "32\n.voice"),
                head + "NOP\n"*257, head + "NOP\n.fx\n" + "NOP\n"*512):
        source.write_text(bad)
        cli("asm", source, "-o", patch, bad=True)
        assert patch.read_bytes() == before


def test_invalid_input(directory):
    head = ".version 2\n.patch 1\n.voices 32\n.voice\n"
    source = directory / "bad.asm"
    output = directory / "bad.dsp"
    bodies = ["", "ADD R0,R1,R2", "PARAM R1,8", "LOAD R1,8", "STORE R1,8", "WAVE R1,R1,16",
              "RAMP R1,R2,R3,131072", "LIT R2,-4194305", "LIT R2,4194304", "SHL R1,R0,24",
              "GETACC R8", "SETACC R1,R2\nWGET R1,1", "WMAC R1,R2\nMAC R1,R2",
              "FMAC 512", "FSET 8", "DWRITE R1,0", "INPUT R1,0", "RANDOM",
              "ADD R1,,R2,R3", "NOP,", "NOP\n.fx\nNOP", "NOP\n.fx", "NOP\n.voice\nNOP",
              "NOP\n.control\nLEFT R0\nNOP\nNOP\nNOP", "NOP\n.control\nCONTROL R1,0\nNOP\nNOP\nNOP",
              "NOP\n.fx\nDWRITE R0,1\nDWRITE R1,1\nNOP\nNOP", "NOP\n"*41, "NOP\0NOP", "#"*1024]
    for body in bodies:
        source.write_bytes((head + body).encode())
        cli("asm", source, "-o", output, bad=True)
    for detail in (".patch 0", ".param 1, 16777216", ".wave 8192, 1", ".wave 1, 32768",
                   ".param 1,1\n.param 1,2", ".voices 32", ".version 1"):
        source.write_text(head.replace(".voice\n", detail + "\n.voice\nNOP"))
        cli("asm", source, "-o", output, bad=True)
    assert not output.exists()


def test_bad_images(directory, tone, echo):
    bad = directory / "invalid.dsp"
    for original, wrong in ((tone, {12: 0x80000308, 32: 0x64000000, 68: 1, 1056: 0x01000000,
                                  2080: 0x00008000}),
                            (echo, {12: 0x08020308, 32: 0x80000000, 2080: 0xFF000000,
                                    3104: 0xFFFF7FFF})):
        data = original.read_bytes()
        for raw in (data[:-1], data + b"x", data[:28] + bytes(4) + data[32:]):
            bad.write_bytes(raw)
            cli("check", bad, bad=True)
        wrong.update({0: 0, 4: 0x00010002, 8: 0, 16: 48000, 20: 9, 24: 1, 36: 0x09020000,
                      40: 0xFFFFFFFF})
        for offset, value in wrong.items():
            altered = bytearray(data)
            pack_into("<I", altered, offset, value)
            bad.write_bytes(set_crc(altered))
            for verb in ("check", "profile", "disasm"):
                cli(verb, bad, bad=True)


with TemporaryDirectory() as temp:
    work = Path(temp)
    tone_file, echo_file = test_examples(work)
    test_sid(work)
    test_all_opcodes(work)
    test_boundaries(work)
    test_invalid_input(work)
    test_bad_images(work, tone_file, echo_file)
print("PASS DSP revisions 1 and 2, 35 opcodes, SID vector, assembler, profile and image validation")
