/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "manual.h"
#include "paint.h"

#define MANUAL_FILE "/SYS/HELP/LOGOBOOK.TXT"
#define CHAPTERS 14 /* as many as the list has room for */
#define LIST_TOP 60
#define LIST_ROW 18
#define PAGE_TOP 58
#define PAGE_END (PAGE_TOP + 16 * MANUAL_ROWS)

/* The manual as it was read last. Its page stays split up here, because drawing and the buttons
 * ask about it many times. */
static char manual[SOURCE + 1];
static char titles[CHAPTERS][MANUAL_COLUMNS + 1], body[MANUAL_TEXT], sample[MANUAL_TEXT];
static int chapters, pages, page, chapter;
static bool reading; /* a page is open, rather than the list of chapters */

static void open_shelf(void)
{
    change_panel(SHELF);
    focus = ACT_EXAMPLES;
}

static void open_list(void)
{
    change_panel(MANUAL);
    focus = 0;
    reading = false;
}

/* The first page of a chapter, and for the chapter after the last one the end of the pages. */
static int first_page(int of)
{
    return of < chapters ? manual_chapter_page(manual, of) : pages;
}

static void open_page(int next)
{
    if (next < 0 || next >= pages) {
        return;
    }
    page = next;
    bool whole = manual_page(manual, page, body, sizeof body, sample, sizeof sample);
    chapter = chapters - 1;
    while (first_page(chapter) > page) {
        chapter--;
    }
    change_panel(MANUAL);
    if (!reading) {
        focus = 0;
        reading = true;
    }
    if (!whole) {
        message("This page is too long. Some of it is missing.");
    }
}

static bool read_manual(void)
{
    int size = FileSize(MANUAL_FILE);
    if (size == KERR_NOT_FOUND) {
        message("The manual is not on this disk.");
        return false;
    }
    chapters = pages = 0;
    if (size > 0 && size <= SOURCE && FileRead(MANUAL_FILE, (uint8_t *)manual, SOURCE) == size) {
        manual[size] = 0;
        chapters = manual_chapters(manual);
        pages = manual_pages(manual);
    }
    if (!chapters) {
        message("Cannot read the manual. Check the disk.");
        return false;
    }
    if (chapters > CHAPTERS) {
        chapters = CHAPTERS;
    }
    for (int i = 0; i < chapters; i++) {
        manual_title(manual, i, titles[i], sizeof titles[i]);
    }
    if (chapter >= chapters) {
        chapter = 0;
    }
    return true;
}

bool manual_example(void)
{
    return panel == MANUAL && reading && *sample;
}

int manual_place(void)
{
    return page;
}

/* The manual can be gone by now, and then the child's own paper stays. */
void return_to_manual(int from)
{
    reading = false;
    open_page(from);
}

/* One step back: from a page to the list of chapters, to the shelf, and to the paper. */
static void step_back(void)
{
    if (panel == MANUAL && reading) {
        open_list();
    } else if (panel == SHELF) {
        change_panel(DRAW);
    } else {
        open_shelf();
    }
}

static bool manual_action(int action)
{
    switch (action) {
    case ACT_PREVIOUS:
    case ACT_NEXT:
        open_page(page + (action == ACT_NEXT ? 1 : -1));
        return true;
    case ACT_TRY:
        try_example(sample);
        return true;
    case ACT_EDIT_EXAMPLE:
        open_example(sample, LESSONS + page);
        return true;
    case ACT_CHAPTERS:
        open_list();
        return true;
    default:
        return false;
    }
}

bool shelf_action(int action)
{
    switch (action) {
    case ACT_BOOK:
        if (panel == SHELF) {
            change_panel(DRAW);
        } else {
            open_shelf();
        }
        return true;
    case ACT_EXAMPLES:
    case ACT_WORDS:
        word_book = action == ACT_WORDS;
        change_panel(BOOK);
        return true;
    case ACT_MANUAL:
        if (read_manual()) {
            open_list();
        }
        return true;
    case ACT_BACK:
        if (panel != SHELF && panel != BOOK && panel != MANUAL) {
            return false;
        }
        step_back();
        return true;
    default:
        return panel == MANUAL && manual_action(action);
    }
}

/* Enter in the main area, and the arrows, which move the choice in the list. */
void manual_accept(void)
{
    if (!reading) { /* the chapter that was read last goes on at its page */
        int first = first_page(chapter);
        open_page(page >= first && page < first_page(chapter + 1) ? page : first);
    } else if (*sample) {
        try_example(sample);
    } else {
        open_page(page + 1);
    }
}

void manual_move(int step)
{
    if (reading) {
        open_page(page + step);
    } else {
        chapter = (chapter + chapters + step) % chapters;
    }
}

/* Copy a line, as much as the page is wide, and give the start of the next one. */
static const char *copy_line(char *line, const char *s)
{
    int n = 0;
    for (; *s && *s != '\n'; s++) {
        if (n < MANUAL_COLUMNS) {
            line[n++] = *s;
        }
    }
    line[n] = 0;
    return *s ? s + 1 : s;
}

/* The details of the shelf and the manual that change their buttons. */
void shelf_screen(Screen *out)
{
    out->reading = reading;
    out->sample = reading && *sample;
    out->first_page = page == 0;
    out->last_page = page == pages - 1;
    out->manual = from_manual();
}

void shelf_view(void)
{
    text(16, 44, "Book", 11, 1);
    text(112, 96, "What would you like to open?", 7, 1);
}

static void page_view(void)
{
    int first = first_page(chapter), next = first_page(chapter + 1);
    digits(400, 38, (page - first + 1) * UNIT, 10, 1);
    text(424, 38, "/", 13, 1);
    digits(440, 38, (next - first) * UNIT, 7, 1);

    char line[MANUAL_COLUMNS + 1];
    int y = PAGE_TOP;
    for (const char *s = body; *s && y < PAGE_END; y += 16) {
        s = copy_line(line, s);
        bool heading = s[0] == '\n' && y == PAGE_TOP;
        text(16, y, line, heading ? 10 : 7, 1);
    }
    if (!*sample) {
        return;
    }
    int rows = 0;
    for (const char *s = sample; *s; s++) {
        rows += *s == '\n';
    }
    int bottom = y + 16 * rows + 1;
    box(40, y - 3, 432, (bottom < PAGE_END + 1 ? bottom : PAGE_END + 1) - (y - 3), 0);
    for (const char *s = sample; *s && y < PAGE_END; y += 16) {
        s = copy_line(line, s);
        text(48, y, line, 7, 0);
    }
}

void manual_view(void)
{
    text(16, 38, reading ? titles[chapter] : "Manual", 11, 1);
    if (reading) {
        page_view();
        return;
    }
    text(80, 38, "Choose a chapter to read.", 7, 1);
    for (int i = 0; i < chapters; i++) {
        text(16, LIST_TOP + i * LIST_ROW, titles[i], i == chapter ? 10 : 7, 1);
    }
}

void manual_click(int y)
{
    int row = (y - LIST_TOP) / LIST_ROW;
    if (!reading && y >= LIST_TOP && row < chapters) {
        chapter = row;
        manual_accept();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
