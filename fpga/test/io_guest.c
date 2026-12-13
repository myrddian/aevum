// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
/* A native C32N boot payload. The testbench mounts media and sends a key event. */
#define WORD(address) (*(volatile unsigned *)(address))
#define TIMER 0xf0052000u
#define INPUT 0xf0051000u
#define LIST 0xf005e100u
#define RESULT 0x6000u

static void wait_job(unsigned bank)
{
    while ((WORD(bank + 40) & 255u) < 9u) {
    }
}

static int disk_sector(void)
{
    WORD(LIST + 16) = 0x4000;
    WORD(LIST + 20) = 512;
    WORD(LIST + 24) = 4;
    WORD(LIST + 80) = 7;
    WORD(LIST + 36) = 4;
    wait_job(LIST);
    return WORD(LIST + 40) == 9 && WORD(LIST + 60) == 128 &&
           WORD(0x4000u) == 0x41014100u && WORD(0x41fcu) == 0x41ff41feu;
}

static int sound_list(void)
{
    unsigned bank = LIST + 128u;
    WORD(0x4400u) = 0x1005b414;
    WORD(0x4404u) = 193;
    WORD(0x4408u) = 0x50000003;
    WORD(0x440cu) = 0;
    WORD(0x4410u) = 0;
    WORD(0x4414u) = 0;
    WORD(bank) = 0x4400;
    WORD(bank + 4) = 3;
    WORD(bank + 24) = 0x101;
    WORD(bank + 36) = 1;
    wait_job(bank);
    return WORD(bank + 40) == 9 && WORD(bank + 48) == 0x10008 && WORD(0xf005b414u) == 193;
}

static int console_row(void)
{
    unsigned bank = LIST + 256u;
    for (unsigned i=0; i<40; i++) WORD(0x4800u + 4*i) = 0x1f421e41u+i;
    WORD(bank + 16) = 0x4800;
    WORD(bank + 20) = 160;
    WORD(bank + 24) = 8;
    WORD(bank + 80) = 0xf00570a0;
    WORD(bank + 36) = 4;
    wait_job(bank);
    return WORD(bank + 40) == 9 && WORD(bank + 60) == 40 &&
           WORD(0xf00570a0u) == 0x1f421e41 && WORD(0xf005709cu) == 0x07200720;
}

static int stream_pcm(void)
{
    unsigned bank = LIST + 384u;
    WORD(0x4900u) = 0x40000000;
    WORD(0x4904u) = 0;
    WORD(0x4920u) = 0x4a00;
    WORD(0x4924u) = 64;
    WORD(0x4928u) = 3;
    WORD(0x492cu) = 0;
    WORD(0x4a00u) = 0x40002000;
    WORD(0x4a04u) = 0x20004000;
    WORD(0x4a08u) = 0xf0001000;
    WORD(bank) = 0x4900;
    WORD(bank + 4) = 1;
    WORD(bank + 8) = 0x4920;
    WORD(bank + 12) = 1;
    WORD(bank + 16) = 0x4a00;
    WORD(bank + 20) = 256;
    WORD(bank + 24) = 1;
    WORD(bank + 36) = 1;
    while ((WORD(bank + 40) & 255u) < 5u) {
    }
    if (WORD(bank + 76) != 64) return 0;
    WORD(bank + 72) = 3;
    wait_job(bank);
    return WORD(bank + 40) == 9 && WORD(bank + 48) == 0x190000;
}

static int timed_voice(void)
{
    unsigned bank = LIST + 128u;
    unsigned target = WORD(0xf005e004u) + 8;
    WORD(0x4400u) = 0x20000006;
    WORD(0x4404u) = target;
    WORD(0x4408u) = 0x1005b414;
    WORD(0x440cu) = 71;
    WORD(0x4410u) = 0x50000001;
    WORD(0x4414u) = 0;
    WORD(0x4418u) = 0x60000003;
    WORD(0x441cu) = 2;
    WORD(0x4420u) = 0;
    WORD(0x4424u) = 0;
    WORD(bank + 4) = 5;
    WORD(bank + 36) = 1;
    wait_job(bank);
    return WORD(bank + 40) == 9 && WORD(bank + 48) == 0x10002 && WORD(0xf005b414u) == 71;
}

int _start(void)
{
    WORD(RESULT) = 1;
    if (WORD(0xfffe0000u) != 0x13579bdfu || WORD(0xfffe0004u) != 0) return 1;
    WORD(RESULT) = 2;
    WORD(TIMER) = 1;
    if (!WORD(TIMER + 8) || !(WORD(0xf005a000u) & 1u)) return 2;
    while (WORD(INPUT) == 0) {
    }
    if (WORD(INPUT + 4) != 0x01010004u) return 3;
    WORD(RESULT) = 4;
    if (!disk_sector()) return 4;
    WORD(RESULT) = 5;
    if (!sound_list()) return 5;
    if (!console_row()) return 6;
    if (!stream_pcm()) return 7;
    if (!timed_voice()) return 8;
    WORD(RESULT) = 0x600dcafeu;
    return 0;
}
