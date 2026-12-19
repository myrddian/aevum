// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

/* Run on the compact profile with the real CSC and SDRAM. The edge counter in
 * context 15 must advance with Timer 1, at 16 MHz, also while list DMA holds
 * the CPU for its snoops. Software computes timer deadlines from the counter. */
#define RAM(a) (*(volatile unsigned *)(a))
#define PERIOD1 0xf0052010u
#define EXPIRED1 0xf0052018u
#define LIST 0x30080u
#define DESC 0x300a0u
#define SRC 0x40000u
#define DST 0x50000u
#define SLEEP 16000u /* 1 ms */
#define WORDS 1024u
/* Arming and polling cost a few edges. The counter at 32 MHz would read 2 x SLEEP. */
#define SLACK 64u

static volatile unsigned *port(void)
{
    return (volatile unsigned *)0xf005e100u;
}

static void start_copy(void)
{
    volatile unsigned *p = port();

    RAM(LIST) = 0x30000000;
    RAM(LIST + 4) = 0;
    RAM(LIST + 8) = 0;
    RAM(LIST + 12) = 0;
    RAM(DESC) = SRC;
    RAM(DESC + 4) = DST;
    RAM(DESC + 8) = WORDS;
    RAM(DESC + 12) = 0;
    p[0] = LIST;
    p[1] = 2;
    p[2] = DESC;
    p[3] = 1;
    p[9] = 1;
}

static int copy_done(void)
{
    volatile unsigned *p = port();
    unsigned limit = 200000;

    while (limit-- && (p[10] & 15) < 9) {
    }
    return p[10] == 9 && p[15] == WORDS;
}

/* Sleep on Timer 1 and return the edges the counter saw. */
static unsigned timed_sleep(void)
{
    unsigned start = __builtin_rdctx(15);

    RAM(PERIOD1) = SLEEP;
    while ((RAM(EXPIRED1) & 1u) == 0) {
    }
    RAM(PERIOD1) = 0;
    return __builtin_rdctx(15) - start;
}

int _start(void)
{
    unsigned i;
    unsigned edges;

    for (i = 0; i < 2; i++) {
        edges = timed_sleep();
        if (edges < SLEEP || edges > SLEEP + SLACK) {
            return 20 + i;
        }
    }
    for (i = 0; i < 2; i++) {
        start_copy();
        edges = timed_sleep();
        if (!copy_done()) {
            return 9;
        }
        if (edges < SLEEP || edges > SLEEP + SLACK) {
            return 30 + i;
        }
    }
    return 42;
}
