/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

#include <string.h>

/* Print receives a pointer to a v7 argument block. Marshal one conversion
 * at a time, so no vararg or string pointer ever crosses into the supervisor
 * formatter. Limit field widths before it does decimal arithmetic. */
#define FMT_BYTES 512u

static int32_t print_string(const char *spec, uint32_t va)
{
    char short_text[128];
    int32_t result = user_string_in(short_text, va, sizeof short_text);
    char *text;

    if (result < 0) {
        return result;
    }
    if (result < (int32_t)sizeof short_text) {
        return console_print(spec, short_text);
    }
    text = (char *)PagesTake(1);

    if (!text) {
        return KERR_NO_SPACE;
    }
    result = user_string_in(text, va, PAGE_SIZE);
    if ((uint32_t)result < PAGE_SIZE) {
        result = console_print(spec, text);
    } else {
        result = KERR_FAULT;
    }
    PagesGive((uint32_t)text);
    return result;
}

static int32_t output(uint32_t format, uint32_t args)
{
    char text[FMT_BYTES];
    char *p = text;
    int32_t total = 0;

    if ((uint32_t)user_string_in(text, format, sizeof text) >= sizeof text) {
        return KERR_FAULT;
    }
    while (*p) {
        char *begin = p;
        uint32_t value = 0;
        uint32_t width = 0;
        char conv;
        char next;
        int32_t sent;

        while (*p && *p != '%') {
            p++;
        }
        if (begin != p) {
            next = *p;
            *p = 0;
            cons32_puts(begin);
            *p = next;
            total += p - begin;
        }
        if (!*p) {
            break;
        }
        begin = p++;
        while (*p == '-' || *p == '0') {
            p++;
        }
        while (*p >= '0' && *p <= '9') {
            width = width * 10u + (*p++ - '0');
            if (width > PAGE_SIZE) {
                return KERR_INVALID;
            }
        }
        conv = *p;
        if (!conv || !strchr("duxcs%", conv)) {
            cons32_putc('%');
            total++;
            continue;
        }
        if (conv != '%') {
            if (user_copy_in(&value, args, 4) != 0) {
                return KERR_FAULT;
            }
            args += 4;
        }
        p++;
        next = *p;
        *p = 0;
        sent = conv == 's' ? print_string(begin, value) : console_print(begin, value);
        *p = next;
        if (sent < 0) {
            return sent;
        }
        total += sent;
    }
    return total;
}

static int32_t print(const uint32_t *args)
{
    uint32_t fmt;

    return user_copy_in(&fmt, args[0], 4) ? KERR_FAULT : output(fmt, args[0] + 4u);
}

static int32_t vprint(const uint32_t *args)
{
    return output(args[0], args[1]);
}

const PService protected_print_services[] = {
    { &console_print, 1, false, false, &print },
    { &console_vprint, 2, false, false, &vprint },
};

const uint32_t protected_print_count = sizeof protected_print_services / sizeof protected_print_services[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
