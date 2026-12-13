/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "paint.h"

#define WATCH_ROWS 6
#define CODE_COLUMNS 28
#define DIVIDE 268

static bool paper_only;
static int page, selected = -1;

void debug_step(void)
{
    vm.assignment = 0;
    selected = -1;
    page = -1;
    paper_only = false;
}

static int selection(void)
{
    int index = selected < 0 ? vm.assignment - 1 : selected;
    return index < world->bindings ? index : -1;
}

static int first_page(void)
{
    if (page >= 0) {
        return page;
    }
    int n = selection();
    return n < 0 ? 0 : (world->bindings - 1 - n) / WATCH_ROWS;
}

static int page_count(void)
{
    return (world->bindings + WATCH_ROWS - 1) / WATCH_ROWS;
}

/* Preserve the original coordinates and put the panels opposite the turtle. */
static int top(void)
{
    int y = 160 - pixel(sheet->t.y);
    if (sheet->t.edge == WRAPPING) {
        y = wrap(y, PAPER);
    }
    return y >= 192 ? 32 : 244;
}

static void turn_page(int step)
{
    int pages = page_count();
    if (pages > 1) {
        page = (first_page() + pages + step) % pages;
        selected = world->bindings - page * WATCH_ROWS - 1;
    }
}

bool debug_key(int scan)
{
    if (!vm.paused) {
        return false;
    }
    if (scan == 60) {
        paper_only = !paper_only;
    } else if (!paper_only && (scan == 75 || scan == 78 || scan == 80 || scan == 79)) {
        turn_page(scan == 75 || scan == 80 ? -1 : 1);
    } else if (!paper_only && (scan == 81 || scan == 82) && world->bindings) {
        int count = world->bindings;
        int i = selection();
        selected = i < 0 ? count - 1 : (i + count + (scan == 81 ? -1 : 1)) % count;
        page = (count - selected - 1) / WATCH_ROWS;
    } else {
        return false;
    }
    dirty = true;
    return true;
}

void debug_click(int x, int y)
{
    if (y < 32 && x >= 384) {
        debug_key(60);
        return;
    }
    int row = y - top();
    if (paper_only || row < 0 || row >= 144 || x < DIVIDE) {
        return;
    }
    if (row < 24) {
        turn_page(x < 440 ? -1 : 1);
    } else {
        int n = world->bindings - first_page() * WATCH_ROWS - 1 - (row - 24) / 20;
        if (n >= 0) {
            selected = n;
        }
    }
}

static void status(void)
{
    char name[17];
    int iteration, count;
    int depth = watch_context(name, sizeof name, &iteration, &count);
    box(0, 0, WIDTH, 32, 1);
    text(8, 8, "Paused", 10, 1);
    text(76, 8, depth ? name : vm.prompt ? "Prompt" : "Program", 7, 1);
    if (depth) {
        text(208, 8, "#", 13, 1);
        digits(216, 8, depth * UNIT, 12, 1);
    }
    if (count) {
        char label[28];
        strcpy(label, count > 99999 ? "" : "Loop ");
        format(iteration * UNIT, label + strlen(label));
        strcat(label, "/");
        format(count * UNIT, label + strlen(label));
        text(244, 8, label, 11, 1);
    }
    box(384, 3, 92, 26, 12);
    text(396, 8, paper_only ? "F3 Watch" : "F3 Paper", 1, 12);
}

/* Each word retains the offset in the source that produced it. RUN can
 * execute older or generated lists. Never highlight unrelated editor text. */
static const char *source(int *offset)
{
    uint32_t origin = vm.location & 0xffff0000u;
    *offset = vm.location & 65535;
    if (origin && origin == world->program) {
        return project->editor.code;
    }
    if (origin && origin == vm.origin && vm.prompt) {
        return project->draft;
    }
    return NULL;
}

static void source_row(const char *s, int row, int y, int column)
{
    int skip = column >= CODE_COLUMNS ? column - 7 : 0;
    int bg = column < 0 ? 1 : 12;
    if (column >= 0) {
        box(4, y - 2, DIVIDE - 8, 19, bg);
    }
    digits(8, y, row * UNIT, column < 0 ? 13 : 1, bg);
    s += skip;
    for (int i = 0; i < CODE_COLUMNS && s[i] && s[i] != '\n'; i++) {
        char letter[2] = {0};
        letter[0] = s[i] == '\t' ? ' ' : s[i];
        bool active = column >= 0 && i + skip >= column && i + skip < column + vm.width;
        text(40 + i * 8, y, letter, column < 0 ? 7 : 1, active ? 10 : bg);
    }
}

static void code_view(int y)
{
    int offset;
    const char *src = source(&offset);
    text(8, y + 4, "Step", 12, 1);
    char action[24];
    copy_text(action, *vm.active ? vm.active : "Thinking...", sizeof action);
    text(60, y + 4, action, 11, 1);
    if (!src || offset >= (int)strlen(src)) {
        text(12, y + 36, "Evaluating instructions", 7, 1);
        text(12, y + 56, "outside this page.", 7, 1);
        return;
    }
    int line = 1, start = 0;
    for (int i = 0; i < offset; i++) {
        if (src[i] == '\n') {
            line++;
            start = i + 1;
        }
    }
    int row = line > 3 ? line - 3 : 1;
    int pos = 0;
    for (int i = 1; i < row; i++) {
        pos = strchr(src + pos, '\n') - src + 1;
    }
    for (int i = 0; i < WATCH_ROWS && src[pos]; i++, row++) {
        source_row(src + pos, row, y + 26 + 20 * i, row == line ? offset - start : -1);
        const char *end = strchr(src + pos, '\n');
        if (!end) {
            break;
        }
        pos = end - src + 1;
    }
}

static void variables(int y)
{
    text(280, y + 4, "Variables", 12, 1);
    if (page_count() > 1) {
        digits(364, y + 4, (first_page() + 1) * UNIT, 7, 1);
        text(412, y + 4, "<    >", 10, 1);
    }
    if (!world->bindings) {
        text(280, y + 30, "No names yet.", 7, 1);
        text(280, y + 56, "Try this in Editor", 13, 1);
        text(280, y + 78, "MAKE \"SIDE 30", 11, 1);
    }
    for (int i = 0; i < WATCH_ROWS; i++) {
        int index = world->bindings - 1 - first_page() * WATCH_ROWS - i;
        if (index < 0) {
            break;
        }
        int line = y + 26 + 20 * i;
        Binding *b = &world->vars[index];
        char name[10], value[12];
        copy_text(name, text_of(b->name), sizeof name);
        preview_value(value, sizeof value, b->value);
        int bg = index == vm.assignment - 1 ? 10 : index == selection() ? 12 : 1;
        if (bg != 1) {
            box(276, line - 2, 200, 19, bg);
        }
        text(280, line, index < vm.globals ? "G" : "L", bg == 1 ? 13 : 1, bg);
        text(296, line, name, bg == 1 ? 7 : 1, bg);
        text(376, line, value, bg == 1 ? 11 : 1, bg);
    }
}

static void detail(int y)
{
    int i = selection();
    box(0, y, WIDTH, 28, 0);
    if (i < 0) {
        text(12, y + 6, "F6 Step   F5 Continue   G Global   L Local", 7, 0);
        return;
    }
    Binding *b = &world->vars[i];
    char line[58], name[17], value[42];
    strcpy(line, i < vm.globals ? "Global " : "Local ");
    copy_text(name, text_of(b->name), sizeof name);
    strcat(line, name);
    strcat(line, "  ");
    if (i == vm.assignment - 1 && *vm.before) {
        strcat(line, vm.before);
        strcat(line, " -> ");
    } else {
        strcat(line, "= ");
    }
    int room = sizeof line - strlen(line);
    preview_value(value, room < (int)sizeof value ? room : (int)sizeof value, b->value);
    strcat(line, value);
    text(12, y + 6, line, 10, 0);
}

void debug_draw(void)
{
    status();
    if (!paper_only) {
        int y = top();
        box(0, y, WIDTH, 172, 1);
        box(0, y, WIDTH, 1, 13);
        box(DIVIDE, y, 1, 144, 13);
        code_view(y);
        variables(y);
        detail(y + 144);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
