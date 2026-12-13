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
    return sum(6);
}
