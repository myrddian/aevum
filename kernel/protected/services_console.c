/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"
#include "../vcon.h"

static int32_t word(uint32_t dst, uint32_t value)
{
    return dst ? user_copy_out(dst, &value, sizeof value) : 0;
}

static int32_t cursor(const uint32_t *a)
{
    int32_t x, y;
    int32_t result = ConCursor(a[0], &x, &y);

    if (!result && (word(a[1], x) || word(a[2], y))) {
        return KERR_FAULT;
    }
    return result;
}

static int32_t edges(const uint32_t *a)
{
    uint32_t hi, lo;
    int32_t result = TimeEdges64(&hi, &lo);

    if (!result && (word(a[0], hi) || word(a[1], lo))) {
        return KERR_FAULT;
    }
    return result;
}

/* Only the bits set by vcon_read_rows name initialized bytes. Pass adjacent
 * dirty rows in one copy. An omitted row must keep its user contents. */
static int32_t changed_rows(const uint32_t *a, uint32_t buffer)
{
    ConRowsInfo info;
    uint32_t stride;
    int32_t result;

    if (user_copy_in(&info, a[3], sizeof info)) {
        return KERR_FAULT;
    }
    result = vcon_read_rows(a[0], (void *)buffer, a[2], &info, &stride);
    if (result < 0) {
        return result;
    }
    if (user_copy_out(a[3], &info, sizeof info)) {
        return KERR_FAULT;
    }
    for (uint32_t row = 0; row < VCON_MAX_ROWS;) {
        uint32_t first = row;
        while (row < VCON_MAX_ROWS && (info.rows[row >> 5] & (1u << (row & 31u)))) {
            row++;
        }
        if (row == first) {
            row++;
        } else {
            uint32_t offset = first * stride;
            if (user_copy_out(a[1] + offset, (void *)(buffer + offset), (row - first) * stride)) {
                return KERR_FAULT;
            }
        }
    }
    return result;
}

static int32_t grid(const uint32_t *a, bool rows)
{
    uint32_t bytes = a[2];
    uint32_t buffer;
    int32_t result = KERR_FAULT;

    if (!bytes || bytes > 65536u || user_check(a[1], bytes, true)) {
        return KERR_INVALID;
    }
    buffer = PagesTake((bytes + PAGE_SIZE - 1u) / PAGE_SIZE);
    if (!buffer) {
        return KERR_NO_SPACE;
    }
    if (rows) {
        result = changed_rows(a, buffer);
        PagesGive(buffer);
        return result;
    }
    /* A resize can leave even a prefix untouched. Preserve the
     * caller's bytes for rows the console did not write. */
    if (user_copy_in((void *)buffer, a[1], bytes)) {
        PagesGive(buffer);
        return KERR_FAULT;
    }
    result = ConCells(a[0], (void *)buffer, bytes);
    /* ConCells reports the full grid even for short buffers. */
    if (result >= 0 && user_copy_out(a[1], (void *)buffer, bytes)) {
        result = KERR_FAULT;
    }
    PagesGive(buffer);
    return result;
}

static int32_t cells(const uint32_t *a)
{
    return grid(a, false);
}

static int32_t rows(const uint32_t *a)
{
    return grid(a, true);
}

static int32_t surface(const uint32_t *a)
{
    uint8_t *pixels;
    int32_t w, h;
    uint32_t va;
    int32_t result;

    kernel_lock();
    /* Console zero aliases the current console. Map the real id so a
     * parent's pointer and the child's ConSurface(0) refer to one VA. */
    va = SURFACE_VA(a[0] ? a[0] : (uint32_t)sched_current()->vcon->id);
    result = ConSurface(a[0], &pixels, &w, &h);
    if (!result && a[1] && !protected_view(va, (uint32_t)pixels, w * h, PTE_W)) {
        result = KERR_NO_SPACE;
    }
    kernel_unlock();
    if (!result && (word(a[1], va) || word(a[2], w) || word(a[3], h))) {
        return KERR_FAULT;
    }
    return result;
}

static int32_t history(const uint32_t *a)
{
    uint32_t va = HISTORY_VA(a[0]);
    uint32_t pa;
    int32_t result = 0;

    kernel_lock();
    pa = (uint32_t)ConScrollback(a[0]);
    if (pa && protected_view(va, pa, sizeof(ConHistory), 0)) {
        result = va;
    }
    kernel_unlock();
    return result;
}

static int32_t damage(const uint32_t *a)
{
    return ConDamage(a[0], a[1], a[2], a[3], a[4]);
}

static int32_t take(const uint32_t *a)
{
    int32_t rect[4] = {0};
    int32_t result;

    if (user_check(a[1], sizeof rect, true)) {
        return KERR_FAULT;
    }
    result = ConDamageTake(a[0], rect);
    if (result >= 0 && user_copy_out(a[1], rect, sizeof rect)) {
        return KERR_FAULT;
    }
    return result;
}

static int32_t locks(const uint32_t *a)
{
    uint32_t stats[CONS32_LOCKS_STATS];

    if (!GraphicsOwned()) {
        return KERR_REFUSED;
    }
    if (a[1] && user_check(a[1], sizeof stats, true)) {
        return KERR_FAULT;
    }
    int32_t result = GraphicsLocks(a[0], stats);

    if (!result && a[1]) {
        return user_copy_out(a[1], stats, sizeof stats);
    }
    return result;
}

const PService protected_console_services[] = {
    { &TimeEdges64, 2, false, false, &edges },
    { &GraphicsLocks, 2, false, false, &locks },
    { &ConCursor, 3, false, false, &cursor },
    { &ConCells, 3, false, false, &cells },
    { &ConRows, 4, false, false, &rows },
    { &ConSurface, 4, false, false, &surface },
    { &ConScrollback, 1, false, false, &history },
    { &ConDamage, 5, false, false, &damage },
    { &ConDamageTake, 2, false, false, &take },
};

const uint32_t protected_console_count = sizeof protected_console_services / sizeof protected_console_services[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
