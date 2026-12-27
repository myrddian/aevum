/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "studio.h"

char filename[41], files[10][41];
int file_count, pending;
static bool loading, scheduled;
static int asking, asking_focus; /* where a question was asked, and the outlined button there */
static char load_buffer[SOURCE + 1];

static bool suffix(const char *s, const char *ext)
{
    int n = strlen(s);
    return n > 4 && same(s + n - 4, ext);
}

bool storage(void)
{
    int rc = DirMake("/WORK/LOGO");
    return !rc || rc == KERR_EXISTS;
}

void file_menu(int mode)
{
    change_panel(mode);
    choice = 0;
    if (mode == FILES) {
        focus = ACT_SAVE_PROGRAM;
        return;
    }
    strcpy(filename, project->file[0] ? project->file : "MYART");
    file_count = 0;
    if (mode != OPEN) {
        return;
    }
    filename[0] = 0;
    if (FileSize("/WORK/LOGO") == KERR_NOT_FOUND) {
        message("Save your first program to see it here.");
        return;
    }
    if (DirList("/WORK/LOGO", (uint8_t *)listing, SOURCE) < 0) {
        message("Cannot list programs.");
        return;
    }
    char *p = listing;
    while (*p && file_count < 10) {
        char *end = strchr(p, '\n');
        if (!end) {
            break;
        }
        *end = 0;
        if (suffix(p, ".LGO")) {
            p[strlen(p) - 4] = 0;
            copy_text(files[file_count++], p, 41);
        }
        p = end + 1;
    }
}

static void path_for(char *path, bool picture)
{
    strcpy(path, PATH);
    strcat(path, filename);
    strcat(path, picture ? ".PIC" : ".LGO");
}

static bool valid_file(void)
{
    if (suffix(filename, ".LGO") || suffix(filename, ".PIC")) {
        filename[strlen(filename) - 4] = 0;
    }
    if (!filename[0] || strlen(filename) > 36 || strchr(filename, '/')) {
        message("Choose a name of 1-36 letters without /.");
        return false;
    }
    return true;
}

static void load(void)
{
    char path[64];
    KFileStat st;
    path_for(path, false);
    if (FileStat(path, &st) || st.is_dir || st.size > SOURCE ||
        FileRead(path, (uint8_t *)load_buffer, SOURCE) != (int)st.size) {
        message("Cannot open this program. Check its name and size.");
        return;
    }
    int n = 0;
    for (uint32_t i = 0; i < st.size; i++) {
        int c = load_buffer[i];
        if (c == '\r' && i + 1 < st.size && load_buffer[i + 1] == '\n') {
            continue;
        }
        if (c != '\n' && c != '\t' && (c < 32 || c > 126)) {
            message("This file needs plain Logo text.");
            return;
        }
        load_buffer[n++] = c;
    }
    load_buffer[n] = 0;
    fresh_page();
    strcpy(project->editor.code, load_buffer);
    strcpy(project->file, filename);
    project->stamp = st.stamp;
    change_panel(EDIT);
    edited();
    message("Opened. Press F5 to run.");
}

/* Cancel is outlined, so Enter alone changes nothing. A question asked inside a question goes back
 * to the same screen. */
void ask(int action)
{
    if (panel != CONFIRM) {
        asking = panel;
        asking_focus = focus;
    }
    pending = action;
    change_panel(CONFIRM);
    focus = ACT_CANCEL;
}

static void save(bool picture, bool overwrite)
{
    char path[64];
    KFileStat st;
    path_for(path, picture);
    int rc = FileStat(path, &st);
    if (rc && rc != KERR_NOT_FOUND) {
        message("Check the disk and file name.");
        return;
    }
    if (!rc && !overwrite) {
        if (!picture && same(filename, project->file) && project->stamp != st.stamp) {
            message("Changed on disk. Please save with a new name.");
            return;
        }
        if (picture || !same(filename, project->file)) {
            ask(REPLACE);
            return;
        }
    }
    uint8_t *data = picture ? sheet->ink : (uint8_t *)project->editor.code;
    int size = picture ? AREA : (int)strlen(project->editor.code);
    if (!storage() || FileWrite(path, data, size) || FileStat(path, &st)) {
        message("Save failed. Check free disk space.");
        return;
    }
    if (picture) {
        changed = false;
        project->art = false;
    } else {
        project->editor.modified = false;
        strcpy(project->file, filename);
        project->stamp = st.stamp;
        edited();
    }
    change_panel(DRAW);
    say("Saved ", false);
    say(path, true);
    if (!picture && project->unkept) {
        message("Saved editor only. History > Keep adds commands.");
    }
}

static void carry_out(int action)
{
    if (action == REPLACE) {
        save(panel == PICTURE, true);
    } else if (action == OPEN_NEW) {
        load();
    } else if (action == LEAVE_EXAMPLE) {
        leave_example();
    } else if (action == LEAVE && !session) {
        quitting = true;
    } else {
        fresh_page();
        if (action == LEAVE) {
            gallery();
        }
    }
}

/* Leave the open picture, after a question if My work cannot keep it. */
void leave_picture(int action)
{
    if (checkpoint()) {
        carry_out(action);
    } else {
        ask(action);
    }
}

void answer_question(bool yes)
{
    change_panel(asking);
    focus = asking_focus;
    if (yes) {
        carry_out(pending);
    }
}

/* From a question. A picture's stays with pictures. */
void save_as(void)
{
    file_menu(pending == REPLACE && asking == PICTURE ? PICTURE : SAVE_AS);
}

void choose_file(void)
{
    if (panel == OPEN && !filename[0] && file_count) {
        strcpy(filename, files[choice]);
    }
    if (!valid_file()) {
        return;
    }
    if (panel == OPEN) {
        leave_picture(OPEN_NEW);
    } else if (panel == SAVE_AS && !project->editor.code[0] && project->entries) {
        change_panel(HISTORY_VIEW);
        choice = project->entries - 1;
        message("Choose a command to Keep, then Save again.");
    } else {
        save(panel == PICTURE, false);
    }
}

void request_file(bool open, const char *name)
{
    if (trial || !name[0] || strlen(name) > 40) {
        fail("Choose a short program name outside a lesson.");
        return;
    }
    loading = open;
    scheduled = true;
    strcpy(filename, name);
}

bool file_requested(void)
{
    return scheduled;
}

void forget_file(void)
{
    scheduled = false;
}

void scheduled_file(void)
{
    if (!scheduled) {
        return;
    }
    scheduled = false;
    int from = panel;
    change_panel(loading ? OPEN : SAVE_AS);
    choose_file();
    if (panel == CONFIRM) {
        asking = from; /* the program asked, not the screen for names */
    }
}

void recovery(void)
{
    if (!project->editor.modified && !project->unkept && !changed) {
        return;
    }
    for (int j = 1; j <= 99; j++) {
        char path[64] = PATH "RECOVER", n[24];
        format(j * UNIT, n);
        strcat(path, n);
        int len = strlen(path);
        strcat(path, ".LGO");
        if (!storage() || FileSize(path) != KERR_NOT_FOUND) {
            continue;
        }
        strcpy(listing, project->editor.code);
        if (FileWrite(path, (uint8_t *)listing, strlen(listing))) {
            break;
        }
        strcpy(path + len, ".TXT");
        listing[0] = 0;
        for (int k = 0; k < project->entries; k++) {
            strcat(listing, project->history[k]);
            strcat(listing, "\n");
        }
        if (FileWrite(path, (uint8_t *)listing, strlen(listing))) {
            break;
        }
        strcpy(path + len, ".PIC");
        if (FileWrite(path, sheet->ink, AREA)) {
            break;
        }
        aevum_puts("Logo recovered work in /WORK/LOGO.\n");
        return;
    }
    aevum_puts("Logo could not save recovery files.\n");
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
