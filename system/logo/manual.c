/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "manual.h"
#include <string.h>

static const char *line_end(const char *s)
{
    while (*s && *s != '\n') {
        s++;
    }
    return s;
}

static const char *next_line(const char *s)
{
    s = line_end(s);
    return *s ? s + 1 : s;
}

static bool opens_chapter(const char *line)
{
    return line[0] == '=' && line[1] == ' ';
}

static bool opens_page(const char *line)
{
    return opens_chapter(line) || (line[0] == '-' && (line[1] == '\n' || !line[1]));
}

/* The line that opens this chapter, or the end of the text. */
static const char *find_chapter(const char *text, int chapter)
{
    while (*text && (!opens_chapter(text) || chapter--)) {
        text = next_line(text);
    }
    return text;
}

/* The pages opened from here up to end. */
static int count_pages(const char *text, const char *end)
{
    int pages = 0;
    for (; text < end; text = next_line(text)) {
        pages += opens_page(text);
    }
    return pages;
}

int manual_chapters(const char *text)
{
    int chapters = 0;
    for (; *text; text = next_line(text)) {
        chapters += opens_chapter(text);
    }
    return chapters;
}

int manual_pages(const char *text)
{
    const char *start = find_chapter(text, 0);
    return count_pages(start, start + strlen(start));
}

int manual_chapter_page(const char *text, int chapter)
{
    const char *start = find_chapter(text, chapter);
    return *start ? count_pages(find_chapter(text, 0), start) : -1;
}

/* Add the line from s up to end, and a newline, when both fit. */
static bool add_line(char *to, int size, const char *s, const char *end)
{
    int used = strlen(to), n = end - s;
    if (used + n + 2 > size) {
        return false;
    }
    memcpy(to + used, s, n);
    to[used + n] = '\n';
    to[used + n + 1] = 0;
    return true;
}

void manual_title(const char *text, int chapter, char *title, int size)
{
    const char *s = find_chapter(text, chapter);
    int n = 0;
    if (*s) {
        s += 2;
    }
    while (n < size - 1 && s[n] && s[n] != '\n') {
        title[n] = s[n];
        n++;
    }
    title[n] = 0;
}

bool manual_page(const char *text, int page, char *body, int size, char *example, int room)
{
    bool fits = true;
    int rows = 0;
    body[0] = example[0] = 0;
    if (page < 0) {
        return false;
    }
    text = find_chapter(text, 0);
    while (*text && (!opens_page(text) || page--)) {
        text = next_line(text);
    }
    if (!*text) {
        return false;
    }
    for (text = next_line(text); *text && !opens_page(text); text = next_line(text)) {
        const char *end = line_end(text);
        bool code = !strncmp(text, "    ", 4);
        if (end == text && *example) {
            continue; /* an empty line after the example only parts it */
        }
        if (rows++ == MANUAL_ROWS) {
            fits = false;
            break;
        }
        if (end - text > MANUAL_COLUMNS) {
            fits = false;
            end = text + MANUAL_COLUMNS;
        }
        fits &= code ? add_line(example, room, text + 4, end) : add_line(body, size, text, end);
    }
    if (!fits) {
        example[0] = 0;
    }
    return fits;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
