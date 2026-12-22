/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "desk.h"
#include "paint.h"

#define MAX_PAGES 999

static int current, count, entries[MAX_PAGES];
static uint32_t stamps[MAX_PAGES + 1], original, touched;
static Cover cards[PICTURES_PER_PAGE];
static bool available[PICTURES_PER_PAGE], pending_save, failed;
static char path[64];

static char *page_path(int id)
{
    strcpy(path, DESK "/000.LWS");
    int i = strlen(DESK) + 1;
    path[i] += id / 100;
    path[i + 1] += id / 10 % 10;
    path[i + 2] += id % 10;
    return path;
}

static int page_id(const char *s)
{
    if (strlen(s) != 7 || !same(s + 3, ".LWS")) {
        return 0;
    }
    int n = 0;
    for (int i = 0; i < 3; i++) {
        if (s[i] < '0' || s[i] > '9') {
            return 0;
        }
        n = n * 10 + s[i] - '0';
    }
    return n;
}

/* The filesystem stamp orders projects without a second file to commit. */
static bool catalogue(void)
{
    count = 0;
    memset(stamps, 0, sizeof stamps);
    int rc = DirList(DESK, (uint8_t *)listing, SOURCE);
    if (rc < 0) {
        return rc == KERR_NOT_FOUND;
    }
    char *s = listing;
    while (*s && count < MAX_PAGES) {
        char *end = strchr(s, '\n');
        if (!end) {
            return false;
        }
        *end = 0;
        int id = page_id(s);
        KFileStat st;
        if (id && !FileStat(page_path(id), &st)) {
            stamps[id] = st.stamp;
            int i = count++;
            while (i && stamps[entries[i - 1]] < st.stamp) {
                entries[i] = entries[i - 1];
                i--;
            }
            entries[i] = id;
        }
        s = end + 1;
    }
    return true;
}

static bool open_page(int id)
{
    if (!restore_page(page_path(id))) {
        return false;
    }
    current = id;
    original = stamps[id];
    pending_save = failed = false;
    return true;
}

void resume_work(void)
{
    if (!catalogue()) {
        message("Cannot read My work. Check the disk.");
        return;
    }
    for (int i = 0; i < count; i++) {
        if (open_page(entries[i])) {
            if (i) {
                message("Newest work unreadable. Opened an older picture.");
            }
            return;
        }
    }
    if (count) {
        message("Cannot read these pictures. Starting fresh.");
    }
}

void edited(void)
{
    if (!trial) {
        pending_save = true;
        failed = false;
        touched = TimeMs();
    }
}

static bool save_failed(const char *reason)
{
    message(reason);
    failed = true;
    return false;
}

bool checkpoint(void)
{
    if (trial || !pending_save) {
        return true;
    }
    KFileStat st;
    int id = current;
    if (!id) {
        if (!storage()) {
            return save_failed("Cannot create My work. Check your disk.");
        }
        int rc = DirMake(DESK);
        if ((rc && rc != KERR_EXISTS) || !catalogue()) {
            return save_failed("Cannot read My work. Check the disk.");
        }
        for (id = 1; id <= MAX_PAGES && stamps[id]; id++) {
        }
        if (id > MAX_PAGES || FileStat(page_path(id), &st) != KERR_NOT_FOUND) {
            return save_failed("No room for more pictures. Save your program.");
        }
    } else if (FileStat(page_path(id), &st) || st.stamp != original) {
        return save_failed("Changed on disk. Save a copy with Ctrl+Shift+S.");
    }
    if (!write_page(path) || FileStat(path, &st)) {
        return save_failed("Not saved. Check disk space, then try My work.");
    }
    current = id;
    original = st.stamp;
    pending_save = failed = false;
    dirty = true;
    return true;
}

void autosave(void)
{
    if (!trial && !vm.depth && pending_save && !failed && TimeMs() - touched >= 1200) {
        checkpoint();
    }
}

int save_colour(void)
{
    return failed ? 8 : pending_save ? 10 : current ? 11 : 13;
}

void fresh_page(void)
{
    current = 0;
    original = 0;
    pending_save = failed = false;
    new_project();
}

void copy_page(void)
{
    int old = current;
    char name[41];
    strcpy(name, project->file);
    project->file[0] = 0;
    current = 0;
    edited();
    if (checkpoint()) {
        change_panel(DRAW);
        message("Copy saved. You are working on the copy.");
    } else {
        current = old;
        strcpy(project->file, name);
    }
}

int picture_count(void)
{
    return count;
}

static void covers(void)
{
    int start = choice / PICTURES_PER_PAGE * PICTURES_PER_PAGE;
    for (int i = 0; i < PICTURES_PER_PAGE && i + start < count; i++) {
        available[i] = read_cover(page_path(entries[start + i]), &cards[i]);
    }
    dirty = true;
}

void gallery(void)
{
    if (!checkpoint()) {
        return;
    }
    if (!catalogue()) {
        message("Cannot open My work. Check your disk.");
        return;
    }
    choice = 0;
    change_panel(GALLERY);
    covers();
}

void gallery_move(int step)
{
    if (count) {
        int before = choice / PICTURES_PER_PAGE;
        choice = (choice + step % count + count) % count;
        if (choice / PICTURES_PER_PAGE != before) {
            covers();
        }
    }
}

void gallery_open(void)
{
    if (!count) {
        fresh_page();
    } else if (entries[choice] == current) {
        change_panel(DRAW);
    } else if (!open_page(entries[choice])) {
        message("Cannot open this picture. Try another one.");
    } else {
        edited();
    }
}

void gallery_click(int x, int y)
{
    if (y >= 310 && y < 348) {
        if (x < 80 || x >= 400) {
            int pages = (count + PICTURES_PER_PAGE - 1) / PICTURES_PER_PAGE;
            if (pages) {
                int next = choice / PICTURES_PER_PAGE + (x < 80 ? pages - 1 : 1);
                choice = next % pages * PICTURES_PER_PAGE;
                covers();
            }
        } else if (x < 192) {
            fresh_page();
        } else if (x < 300) {
            change_panel(DRAW);
            copy_page();
        } else {
            change_panel(DRAW);
        }
    } else if (y >= 70 && y < 302) {
        int pos = choice / PICTURES_PER_PAGE * PICTURES_PER_PAGE + x / 160 + (y - 70) / 116 * 3;
        if (pos < count) {
            choice = pos;
            gallery_open();
        }
    }
}

void gallery_view(uint8_t *screen)
{
    text(16, 42, "My work", 11, 1);
    text(100, 42, "Pick a picture to continue", 7, 1);
    if (count) {
        digits(388, 42, (1 + choice / PICTURES_PER_PAGE) * UNIT, 10, 1);
        text(416, 42, "/", 13, 1);
        digits(436, 42, ((count + PICTURES_PER_PAGE - 1) / PICTURES_PER_PAGE) * UNIT, 7, 1);
    } else {
        text(68, 152, "Your first drawing will appear here.", 7, 1);
        text(68, 178, "Choose New or try Learn.", 12, 1);
    }
    int start = choice / PICTURES_PER_PAGE * PICTURES_PER_PAGE;
    for (int i = 0; i < PICTURES_PER_PAGE && start + i < count; i++) {
        int n = start + i, id = entries[n], x = 8 + (i % 3) * 160, y = 70 + i / 3 * 116;
        int bg = choice == n ? 12 : 13;
        box(x, y, 144, 106, bg);
        box(x + 2, y + 2, 140, 102, 1);
        Cover *c = &cards[i];
        if (available[i]) {
            for (int r = 0; r < THUMB_H; r++) {
                memcpy(screen + (y + 8 + r) * WIDTH + x + 24, c->thumb + r * THUMB_W, THUMB_W);
            }
        }
        char title[16];
        copy_text(title, !available[i] ? "Unreadable" : c->name[0] ? c->name : "Picture", 11);
        text(x + 12, y + 80, title, current == id ? 11 : 7, 1);
        digits(x + 104, y + 80, id * UNIT, 10, 1);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
