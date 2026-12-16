// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

static volatile unsigned char bytes[6];

static int sum(int n)
{
    if (n == 0) return 0;
    bytes[n - 1] = (unsigned char)(n * 2);
    return bytes[n - 1] + sum(n - 1);
}

int _start(void)
{
    if (__builtin_mulh(-65536, 65536) != -1) return 1;
    if (__builtin_mulq16(-1, 1) != -1) return 2;
    if (__builtin_mulq16(-98304, 163840) != -245760) return 3;
    return sum(6);
}
