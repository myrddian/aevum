/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "desk.h"
#include <stdlib.h>

/* Guest little-endian words and bytes only. No evaluator addresses or C bools
 * on disk. Skip empty groups of eight pixels and keep the pen mask separate
 * from colour so a later SETBG still preserves white ink on white paper. */
#define MAGIC 0x3153574cU
#define EXTRA 32768
/* Include the source terminator and round up to a full word for checksum(). */
#define TEXT_BYTES (SOURCE + 4 + (HISTORY + 1) * LINE)
typedef struct {
    Cover cover;
    uint32_t stamp, kept, seed;
    int point, anchor, top, cursor, entries, rate, editing, globals, data_end;
    int x, y, angle, ink, paper, size, edge, pen, visible;
    uint8_t marks[AREA / 8];
    uint8_t data[AREA + TEXT_BYTES + EXTRA + 4];
} Record;

static Record *rec;
static int at;
static char *code, *draft, *lines[HISTORY];

static bool buffer(void)
{
    if (!rec) {
        rec = malloc(sizeof(Record));
    }
    return rec != NULL;
}

static uint32_t checksum(int size)
{
    uint32_t value = 2166136261u;
    uint32_t *words = (uint32_t *)rec;
    for (int i = 2; i < size / 4; i++) {
        value = (value ^ words[i]) * 16777619u;
    }
    return value;
}

static bool valid_cover(Cover *c)
{
    return c->magic == MAGIC && memchr(c->name, 0, 37) && !strchr(c->name, '/');
}

bool read_cover(const char *path, Cover *c)
{
    return FileRead(path, (uint8_t *)c, sizeof(Cover)) >= (int)sizeof(Cover) && valid_cover(c);
}

static void pack_picture(void)
{
    Turtle *t = &sheet->t;
    rec->x = t->x;
    rec->y = t->y;
    rec->angle = t->angle;
    rec->ink = t->ink;
    rec->paper = t->paper;
    rec->size = t->size;
    rec->edge = t->edge;
    rec->pen = t->pen;
    rec->visible = t->visible;
    memcpy(rec->marks, sheet->marks, sizeof rec->marks);
    memset(rec->cover.thumb, t->paper, sizeof rec->cover.thumb);
    for (int i = 0; i < AREA / 8; i++) {
        int mask = sheet->marks[i];
        if (!mask) {
            continue;
        }
        memcpy(rec->data + at, sheet->ink + i * 8, 8);
        at += 8;
        for (int j = 0; j < 8; j++) {
            if (mask & (1 << j)) {
                int p = 8 * i + j;
                rec->cover.thumb[p / (5 * WIDTH) * THUMB_W + p % WIDTH / 5] = sheet->ink[p];
            }
        }
    }
}

static void put_text(const char *s)
{
    int size = strlen(s) + 1;
    memcpy(rec->data + at, s, size);
    at += size;
}

/* Store global data as words, list starts and list ends, never as source to RUN. */
static bool put_value(Value v, int depth, int limit)
{
    if (at >= limit || depth > 63 || !v) {
        return false;
    }
    if (!list(v)) {
        const char *s = text_of(v);
        if (at + 2 + strlen(s) > (uint32_t)limit) {
            return false;
        }
        rec->data[at++] = 1;
        put_text(s);
        return true;
    }
    rec->data[at++] = 2;
    while (v > NIL) {
        if (!put_value(first(v), depth + 1, limit)) {
            return false;
        }
        v = rest(v);
    }
    if (at >= limit) {
        return false;
    }
    rec->data[at++] = 0;
    return true;
}

static void pack_globals(void)
{
    int start = at;
    rec->globals = world->bindings;
    rec->seed = world->seed;
    for (int i = 0; i < world->bindings; i++) {
        Binding *b = &world->vars[i];
        if (!put_value(b->name, 0, start + EXTRA) || !put_value(b->value, 0, start + EXTRA)) {
            at = start;
            rec->globals = -1;
            message("Saved picture and code. Too much variable data.");
            break;
        }
    }
}

bool write_page(const char *path)
{
    if (!buffer()) {
        return false;
    }
    Editor *e = &project->editor;
    rec->cover.magic = MAGIC;
    memset(rec->cover.name, 0, sizeof rec->cover.name);
    strcpy(rec->cover.name, project->file);
    rec->stamp = project->stamp;
    rec->point = e->point;
    rec->anchor = e->anchor;
    rec->top = e->top;
    rec->cursor = project->cursor;
    rec->entries = project->entries;
    rec->rate = speed;
    rec->editing = panel == EDIT;
    rec->kept = 0;
    at = 0;
    put_text(e->code);
    put_text(project->draft);
    for (int i = 0; i < project->entries; i++) {
        put_text(project->history[i]);
        if (project->kept[i]) {
            rec->kept |= 1u << i;
        }
    }
    pack_globals();
    rec->data_end = at;
    pack_picture();
    while (at % 4) {
        rec->data[at++] = 0;
    }
    int size = sizeof(Record) - sizeof rec->data + at;
    rec->cover.check = checksum(size);
    return !FileWrite(path, (uint8_t *)rec, size);
}

static char *get_text(int cap)
{
    int left = rec->data_end - at;
    if (left <= 0) {
        return NULL;
    }
    char *s = (char *)rec->data + at;
    char *end = memchr(s, 0, cap < left ? cap : left);
    if (!end) {
        return NULL;
    }
    at += end - s + 1;
    return s;
}

static Value get_value(int depth)
{
    if (at >= rec->data_end || depth > 63) {
        return 0;
    }
    int tag = rec->data[at++];
    if (tag == 1) {
        char *s = get_text(EXTRA);
        return s ? word(s) : 0;
    }
    if (tag != 2) {
        return 0;
    }
    Value head = NIL, tail = 0;
    while (at < rec->data_end && rec->data[at]) {
        Value v = get_value(depth + 1);
        if (!v || vm.error[0]) {
            return 0;
        }
        append(&head, &tail, v);
    }
    return at++ < rec->data_end ? head : 0;
}

static bool unpack_globals(void)
{
    for (int i = 0; i < rec->globals; i++) {
        Value name = get_value(0);
        Value data = get_value(0);
        if (!name || list(name) || !data || vm.error[0]) {
            return false;
        }
        bind(name, data, false);
    }
    return at == rec->data_end && !vm.error[0] && rec->globals >= 0;
}

static bool valid(int size)
{
    int header = sizeof(Record) - sizeof rec->data;
    if (size < header || size > (int)sizeof(Record) || size % 4 || !valid_cover(&rec->cover) ||
        rec->cover.check != checksum(size) || rec->entries < 0 || rec->entries > HISTORY ||
        rec->data_end < 2 || rec->data_end > size - header || rec->globals < -1 ||
        rec->globals > BINDINGS || rec->rate < 0 || rec->rate > 2) {
        return false;
    }
    if (rec->x < -LIMIT || rec->y < -LIMIT || rec->angle < 0 || rec->angle >= 360000 ||
        rec->ink < 0 || rec->ink > 15 || rec->paper < 0 || rec->paper > 15 || rec->edge < 0 ||
        rec->edge > UNBOUNDED || rec->pen < 0 || rec->pen > 2 || rec->size < 1 || rec->size > 16) {
        return false;
    }
    at = 0;
    code = get_text(SOURCE + 1);
    draft = get_text(LINE);
    if (!code || !draft || (uint32_t)rec->point > strlen(code) ||
        (uint32_t)rec->anchor > strlen(code) || (uint32_t)rec->top > strlen(code) ||
        (uint32_t)rec->cursor > strlen(draft)) {
        return false;
    }
    for (int i = 0; i < rec->entries; i++) {
        lines[i] = get_text(LINE);
        if (!lines[i]) {
            return false;
        }
    }
    int used = rec->data_end;
    for (int i = 0; i < AREA / 8; i++) {
        if (rec->marks[i]) {
            used += 8;
        }
    }
    return header + ((used + 3) & ~3) == size;
}

static void unpack_picture(void)
{
    Turtle t = {rec->x,    rec->y,    rec->angle, rec->ink,         rec->paper,
                rec->size, rec->edge, rec->pen,   rec->visible != 0};
    sheet->t = t;
    memcpy(sheet->marks, rec->marks, sizeof rec->marks);
    memset(sheet->ink, t.paper, AREA);
    int offset = rec->data_end;
    for (int i = 0; i < AREA / 8; i++) {
        if (rec->marks[i]) {
            memcpy(sheet->ink + i * 8, rec->data + offset, 8);
            offset += 8;
        }
    }
}

bool restore_page(const char *path)
{
    if (!buffer() || !valid(FileRead(path, (uint8_t *)rec, sizeof(Record)))) {
        return false;
    }
    new_project();
    Editor *e = &project->editor;
    strcpy(e->code, code);
    e->point = rec->point;
    e->anchor = rec->anchor;
    e->top = rec->top;
    strcpy(project->file, rec->cover.name);
    project->stamp = rec->stamp;
    strcpy(project->draft, draft);
    project->cursor = rec->cursor;
    project->entries = rec->entries;
    for (int i = 0; i < rec->entries; i++) {
        strcpy(project->history[i], lines[i]);
        project->kept[i] = (rec->kept & (1u << i)) != 0;
        project->unkept |= !project->kept[i];
    }
    speed = rec->rate;
    unpack_picture();
    world->seed = rec->seed;
    bool globals = unpack_globals();
    if (!globals) {
        fresh(world, world->space);
        vm.globals = 0;
    }
    vm.error[0] = 0;
    Value body;
    bool ready = install(e->code, true, &body);
    vm.error[0] = 0;
    change_panel(rec->editing ? EDIT : DRAW);
    message(!ready     ? "Draft restored. Finish the code in Editor."
            : !globals ? "Picture and code restored without variables."
                       : "Welcome back! My work shows your other pictures.");
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
