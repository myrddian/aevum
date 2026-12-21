# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later

"""Assemble a CPU smoke test for the compact MMIO and shared DMA bus."""

import sys

lines = ['; SPDX-FileCopyrightText: 2026 Enzo Reyes','; SPDX-License-Identifier: GPL-3.0-or-later',
         '    NOT A0 ZERO -> M0']
def constant(x, dst):
    prev = 'A0'
    for i in range(32):
        if x & (1<<i):
            lines.append(f'    DEPOSIT {prev} ONE {i} 1 -> {dst}')
            prev = dst
    if not x:
        lines.append(f'    PASS_L A0 ZERO -> {dst}')
def put(a,x):
    constant(a,'A5')
    if x not in (0,1,4):
        constant(x,'A1')
        lines.append('    PASS_L A1 ZERO -> M1')
    lines.append('    PASS_L A5 '+{0:'ZERO',1:'ONE',4:'FOUR'}.get(x,'M1')+' STORE')
def read(a,n):
    constant(a,'A5')
    lines.append(f'    PASS_L A5 ZERO LOAD -> A{n}')
def words(a, seq):
    for i,x in enumerate(seq):
        put(a+i*4,x)

if "--dsp" in sys.argv:
    ramp = 0xf005b01c
    port = 0xf005b600
    put(ramp, 0x44535000)
    put(ramp, 0xba5e1000)
    read(ramp, 2)
    read(port, 3)
    put(port + 4, 1)
    # STOP and COMMIT retire on the following 44.1 kHz tick.
    lines.extend(['    CALL half_tick'] * 2)
    put(port + 4, 2)
    put(port + 16, 0x302)
    put(port + 44, 42)
    # Four voices each issue LIT R1,4096 then LEFT R1 and RIGHT R1.
    for word in (0x04801000, 0x50100000, 0x54100000):
        put(port + 20, word)
    lines.extend(['    PASS_L A5 ZERO STORE'] * 1021)
    read(port + 28, 4)
    put(port + 4, 3)
    lines.extend(['    CALL half_tick'] * 2)
    put(port + 4, 4)
    lines.append("dsp_poll:")
    read(port + 8, 6)
    read(port + 32, 7)
    read(port + 36, 8)
    lines.append("    JMP dsp_poll")
    lines.append("half_tick:")
    lines.extend(['    PASS_L A0 ZERO -> A0'] * 365)
    lines.append("    RET")
    print("\n".join(lines))
    sys.exit(0)

if "--hole" in sys.argv:
    read(0xf005c300,2)
    read(0xf005c370,4)
    read(0xf005c388,6)
    read(0xf005c3fc,3)
    lines.append("stop: JMP stop")
    print("\n".join(lines))
    sys.exit(0)

if "--alias" in sys.argv:
    # All three addresses have identical low 24 bits. End on an intentional fault.
    put(0x0005a004, 0x12345678)
    put(0xf005a004, 0x120)
    read(0x0005a004, 2)
    read(0xf005a004, 3)
    put(0x0105a004, 1)
    lines.append("stop: JMP stop")
    print("\n".join(lines))
    sys.exit(0)

pcm=0xf005b000
channel=pcm+256
synth=pcm+1024
put(pcm,0x3ffff0)
# The readback must distinguish the two beats of a 16-bit SDRAM burst.
for sample in (0x12342000, 0x20002000, 0x20002000, 0x20002000):
    put(pcm+4,sample)
put(pcm,0x3ffff0)
read(pcm+4,2)
put(channel,0x1ffff8)
put(channel+4,0x1fffff)
put(channel+8,0x1ffff8)
put(channel+16,65536)
put(channel+20,128)
put(channel+24,0)
read(channel+20,3)
# Sawtooth on the right, PCM hard left. The two share the output mixer.
for reg,x in [(0,0x10000),(3,0),(4,240),(5,128),(6,255),(2,33)]:
    put(synth+reg*4,x)
put(0xf005a004,0x120)
put(0x3000,0x12345678)
put(0x30fc,0xdeadbeef)
words(0x2000,[0x3000,0x4000,64,0])
# Bank 0 copies 64 words. Bank 1 starts PCM twice, jumps past a bad op,
# then writes one video descriptor and signals over the same bus.
words(0x1000,[0x30000000,0,0x50000001,0,0,0])
words(0x1100,[0x10000000 | ((channel+28)&0xfffffff),71,0x60000002,0,
              0x70000000,4,0x40000000,0,0x10260000,0x12345678,0x50000003,0,0,0])
for bank,base,count in [(0xf005e100,0x1000,3),(0xf005e180,0x1100,7)]:
    words(bank,[base,count,0x2000,1])
put(0xf005e124,1)
put(0xf005e1a4,1)
lines.append('poll:')
read(0xf005e128,4)
read(0xf005e1a8,6)
read(0x4000,7)
read(0x40fc,8)
read(0xf005a000,9)
read(0xf0260000,10)
lines.append('    JMP poll')
print("\n".join(lines))
