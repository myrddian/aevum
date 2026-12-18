// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

/* Run on the compact profile with the real CSC, both list engines and SDRAM.
 * None of these volatile guest RAM writes is a software cache flush. */
#define RAM(a) (*(volatile unsigned *)(a))
#define LIST 0x30080u
#define DESC 0x300a0u
#define SRC  0x30100u
#define CODE 0x30300u
#define DST  0x30200u

typedef int (*fn)(void);

static int transfer(unsigned which, unsigned from, unsigned to, unsigned count)
{
    volatile unsigned *port = (volatile unsigned *)(0xf005e100u + 128 * which);
    unsigned limit = 1000;

    RAM(LIST) = 0x30000000;
    RAM(LIST + 4) = 0;
    RAM(LIST + 8) = 0;
    RAM(LIST + 12) = 0;
    RAM(DESC) = from;
    RAM(DESC + 4) = to;
    RAM(DESC + 8) = count;
    RAM(DESC + 12) = 0;
    port[0] = LIST;
    port[1] = 2;
    port[2] = DESC;
    port[3] = 1;
    port[9] = 1;
    while (limit-- && (port[10] & 15) < 9) {
    }
    return port[10] == 9 && port[15] == count;
}

/* Exercise the same cache indices with opposite values of address bit 24. */
static int upper_ram(void)
{
    unsigned high = 0x01000000u;
    unsigned i;

    RAM(high + SRC) = 0x34567890;
    RAM(SRC) = 0x11223344;
    if (RAM(high + SRC) != 0x34567890 || RAM(SRC) != 0x11223344) {
        return 13;
    }
    RAM(CODE) = 0x00111201;
    RAM(high + CODE) = 0x00111301;
    if (((fn)CODE)() != 18 || ((fn)(high + CODE))() != 19 || ((fn)CODE)() != 18) {
        return 14;
    }
    RAM(high + CODE) = 0x00111401;
    if (((fn)(high + CODE))() != 20) {
        return 15;
    }
    RAM(SRC) = 0x00111501;
    if (!transfer(0, SRC, high + CODE, 1) || ((fn)(high + CODE))() != 21 ||
        ((fn)CODE)() != 18) {
        return 16;
    }
    for (i = 0; i < 4; i++) {
        RAM(high + SRC + 4 * i) = 0x77000000 + i;
        RAM(DST + 4 * i) = 0x99000000 + i;
    }
    if (!transfer(1, high + SRC, high + DST, 4)) {
        return 17;
    }
    for (i = 0; i < 4; i++) {
        if (RAM(high + DST + 4 * i) != 0x77000000 + i || RAM(DST + 4 * i) != 0x99000000 + i) {
            return 18;
        }
    }
    RAM(0x01030404u) = 0x77665544;
    /* Keep both markers clear of the active return stack at RAM end. */
    RAM(0x01030fe0u) = 0x76543210;
    return 0;
}

int _start(void)
{
    unsigned i;

    for (i = 0; i < 8; i++) {
        RAM(SRC + 4 * i) = 0x66660000 + i;
        RAM(DST + 4 * i) = 0x22220000 + i;
    }
    /* Evict one source word. Its dirty alias must survive a snoop. */
    RAM(DST + 0x80c) = 0xdead1234;
    RAM(SRC + 0x804) = 0x76543210;
    *(volatile unsigned char *)(SRC + 2) = 0x55;
    if (!transfer(0, SRC, DST, 8)) {
        return 1;
    }
    for (i = 0; i < 8; i++) {
        if (RAM(DST + 4 * i) != (i == 0 ? 0x66550000 : 0x66660000 + i)) {
            return 2;
        }
    }
    if (RAM(SRC + 0x804) != 0x76543210 || RAM(DST + 0x80c) != 0xdead1234) {
        return 3;
    }
    /* A scalar DMA store must not discard adjacent dirty words. */
    RAM(SRC) = 0x12345678;
    RAM(DST) = 0xabababab;
    RAM(DST + 4) = 0xdeadbeef;
    RAM(DST + 8) = 0x100001;
    if (!transfer(1, SRC, DST + 4, 1)) {
        return 4;
    }
    if (RAM(DST) != 0xabababab || RAM(DST + 4) != 0x12345678 || RAM(DST + 8) != 0x100001) {
        return 5;
    }
    RAM(DST + 0x800) = 0x789abcde;
    if (RAM(DST) != 0xabababab || RAM(DST + 0x800) != 0x789abcde) {
        return 6;
    }
    /* A partial miss must preserve the dirty word at the same index. */
    RAM(0x30320u) = 0x11223344;
    RAM(0x30b20u) = 0x76543210;
    *(volatile unsigned char *)0x30321u = 0x4a;
    if (RAM(0x30b20u) != 0x76543210 || RAM(0x30320u) != 0x11224a44) {
        return 10;
    }
    /* Execute LIT n, RET from a dirty word, then replace by CPU and DMA. */
    RAM(CODE) = 0x00110b01;
    if (((fn)CODE)() != 11) {
        return 7;
    }
    RAM(CODE) = 0x00110c01;
    if (((fn)CODE)() != 12) {
        return 8;
    }
    RAM(SRC) = 0x00110d01;
    if (!transfer(0, SRC, CODE, 1) || ((fn)CODE)() != 13) {
        return 9;
    }
    /* Executing one lane must also see dirty neighbours in the same line.
     * The next entry straddles the boundary between aligned 16-byte lines. */
    RAM(CODE + 4) = 0x00110e01;
    RAM(CODE + 8) = 0x00110f01;
    RAM(CODE + 12) = 0x10010000;
    RAM(CODE + 16) = 0x00000011;
    if (((fn)(CODE + 8))() != 15 || ((fn)(CODE + 4))() != 14 || ((fn)(CODE + 14))() != 16) {
        return 11;
    }
    RAM(SRC) = 0x00111101;
    if (!transfer(1, SRC, CODE + 4, 1) || ((fn)(CODE + 4))() != 17 ||
        ((fn)(CODE + 8))() != 15) {
        return 12;
    }
    if (RAM(0xf005d000u) == 0x02000000u) {
        int result = upper_ram();
        if (result != 0) {
            return result;
        }
    } else if (RAM(0xf005d000u) != 0x01000000u) {
        return 19;
    }
    /* The warm handoff test checks these in both SDRAM chips. */
    RAM(0x30400u) = 0x44556677;
    RAM(0x30ffcu) = 0x11223344;
    return 42;
}
