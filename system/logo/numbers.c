/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "logo.h"

static int overflow(void)
{
    fail("That number is too large.");
    return 0;
}

int plus(int a, int b)
{
    if ((b > 0 && a > LIMIT - b) || (b < 0 && a < -LIMIT - b)) {
        return overflow();
    }
    return a + b;
}

/* Divide a product without needing a wide guest integer. Double the
 * quotient and remainder together for each bit of the multiplier. */
int times_ratio(int a, int b, int c)
{
    if (!c) {
        fail("I cannot divide by zero.");
        return 0;
    }
    bool negative = (a < 0) ^ (b < 0) ^ (c < 0);
    uint32_t x = a < 0 ? -a : a, y = b < 0 ? -b : b, d = c < 0 ? -c : c;
    uint32_t q = 0, r = 0;
    if (!x || !y) {
        return 0;
    }
    if (x <= 0xffffffffu / y) {
        q = x * y / d;
        r = x * y % d;
    } else {
        uint32_t whole = x / d, part = x % d;
        for (uint32_t bit = 1u << 30; bit; bit >>= 1) {
            if (q > LIMIT / 2) {
                return overflow();
            }
            q *= 2;
            r *= 2;
            if (r >= d) {
                r -= d;
                q++;
            }
            if (bit & y) {
                q += whole;
                r += part;
                if (r >= d) {
                    r -= d;
                    q++;
                }
            }
        }
    }
    if (q > LIMIT || (q == LIMIT && r * 2 >= d)) {
        return overflow();
    }
    if (r * 2 >= d) {
        q++;
    }
    return negative ? -(int)q : (int)q;
}

void format(int n, char *out)
{
    if (n < 0) {
        *out++ = '-';
        n = -n;
    }
    int whole = n / UNIT;
    int divisor = 1;
    while (whole / divisor >= 10) {
        divisor *= 10;
    }
    while (divisor) {
        *out++ = '0' + whole / divisor % 10;
        divisor /= 10;
    }
    if (n % UNIT) {
        *out++ = '.';
        for (int i = 100; i && n % (i * 10); i /= 10) {
            *out++ = '0' + n / i % 10;
        }
    }
    *out = 0;
}

bool decimal(const char *s, int *n)
{
    bool minus = *s == '-';
    if (minus || *s == '+') {
        s++;
    }
    bool digits = false, point = false;
    int places = 0, value = 0;
    for (; *s; s++) {
        if (*s == '.' && !point) {
            point = true;
            continue;
        }
        if (*s < '0' || *s > '9') {
            return false;
        }
        digits = true;
        if (point && ++places > 3) {
            if (places == 4 && *s >= '5') {
                if (value == LIMIT) {
                    return false;
                }
                value++;
            }
            continue;
        }
        if (value > (LIMIT - (*s - '0')) / 10) {
            return false;
        }
        value = value * 10 + (*s - '0');
    }
    while (places++ < 3) {
        if (value > LIMIT / 10) {
            return false;
        }
        value *= 10;
    }
    *n = minus ? -value : value;
    return digits;
}

Value numeric(int n)
{
    char buf[24];
    format(n, buf);
    return word(buf);
}

int number(Value v)
{
    int n;
    if (!decimal(text_of(v), &n)) {
        problem(vm.active, " needs a number.");
        return 0;
    }
    return n;
}

int integer(Value v)
{
    int n = number(v);
    if (n % UNIT) {
        fail("Use a whole number.");
    }
    return n / UNIT;
}

Value logical(bool yes)
{
    return word(yes ? "TRUE" : "FALSE");
}

bool truth(Value v)
{
    if (same(text_of(v), "TRUE")) {
        return true;
    }
    if (!same(text_of(v), "FALSE")) {
        fail("Use TRUE or FALSE here.");
    }
    return false;
}

int wrap(int n, int range)
{
    int r = n % range;
    return r < 0 ? r + range : r;
}

int pixel(int n)
{
    return n / UNIT + (n % UNIT >= 500) - (n % UNIT <= -500);
}

/* Reduce to the first quadrant, then evaluate sin in millionths. */
int sine(int angle)
{
    angle = wrap(angle, 360000);
    int sign = angle >= 180000 ? -1 : 1;
    angle %= 180000;
    if (angle > 90000) {
        angle = 180000 - angle;
    }
    if (!angle || angle == 90000) {
        return angle ? sign * 1000000 : 0;
    }
    int x = times_ratio(angle, 3141593, 180000);
    int square = times_ratio(x, x, 1000000);
    int sum = x, term = x;
    for (int i = 2; i <= 12; i += 2) {
        term = times_ratio(-term, square, 1000000 * i * (i + 1));
        sum += term;
    }
    return sign * sum;
}

int angle_of(int x)
{
    int lo = 0, hi = 90000;
    int mag = x < 0 ? -x : x;
    while (hi - lo > 1) {
        int mid = (lo + hi) / 2;
        if (times_ratio(sine(90000 - mid), mag, 1000000) < times_ratio(sine(mid), UNIT, 1000000)) {
            hi = mid;
        } else {
            lo = mid;
        }
    }
    return x < 0 ? -lo : lo;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
