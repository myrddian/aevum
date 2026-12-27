/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "studio.h"

static Space stores[2];
static Project work[2];
static char keys[128];
static uint32_t last_tick, last_move;
static bool submitted;
Project *project;
int panel, mx = -1, my = -1, lesson, choice;
bool inspect, trial;
int key_count;
char answer[LINE], notice[64];
static bool line_open;

void select_project(bool sample)
{
    trial = sample;
    project = &work[sample];
    world = &project->lang;
    if (!world->space) {
        fresh(world, &stores[sample]);
    }
    sheet = &project->page;
    vm.globals = world->bindings;
    changed = project->art;
    line_open = false;
    vm.error[0] = 0;
    notice[0] = 0;
    focus = 0;
    change_panel(DRAW);
}

void change_panel(int next)
{
    if (panel != next) {
        focus = 0;
    }
    panel = next;
    notice[0] = 0;
    dirty = true;
}

void message(const char *s)
{
    copy_text(notice, s, sizeof notice);
    dirty = true;
}

void say(const char *text, bool newline)
{
    do {
        if (!line_open) {
            project->log = (project->log + 1) % ROWS;
            project->messages[project->log][0] = 0;
            line_open = true;
        }
        char *line = project->messages[project->log];
        int n = strlen(line);
        while (*text && *text != '\n' && n < 57) {
            line[n++] = *text++;
        }
        line[n] = 0;
        if (*text == '\n') {
            text++;
            line_open = false;
        }
        if (n == 57) {
            line_open = false;
        }
    } while (*text);
    if (newline) {
        line_open = false;
    }
    project->scroll = 0;
    dirty = true;
}

/* End a run before its end. SAVE and LOAD wait for the end of the run, so they must not act. */
static void abandon_run(void)
{
    cancel();
    submitted = false;
    forget_file();
}

void new_project(void)
{
    Space *s = world->space;
    memset(project, 0, sizeof(Project));
    fresh(world, s);
    vm.globals = 0;
    abandon_run();
    reset_sheet();
    changed = false;
    change_panel(DRAW);
    line_open = false;
    say("Hello! Try FD 100 and press Enter.", true);
    say("Step grows a spiral. Learn gives you a challenge.", true);
}

void reset_drawing(void)
{
    abandon_run();
    memcpy(&project->previous, sheet, sizeof(Sheet));
    project->undo_reset = true;
    reset_sheet();
    changed = false;
    edited();
    change_panel(DRAW);
    if (learning) {
        coach_check();
        return;
    }
    message("Fresh paper. Ctrl+Z brings your drawing back.");
}

void undo_reset(void)
{
    if (project->undo_reset && !changed) {
        memcpy(sheet, &project->previous, sizeof(Sheet));
        project->undo_reset = false;
        changed = true;
        edited();
        if (learning) {
            coach_check();
            return;
        }
        message("Drawing restored.");
    }
}

void history(int move)
{
    int n = project->recall + move;
    if (n < 0 || n > project->entries) {
        return;
    }
    project->recall = n;
    strcpy(project->draft, n ? project->history[project->entries - n] : "");
    project->cursor = strlen(project->draft);
}

static void remember(const char *s)
{
    if (project->entries == HISTORY) {
        memmove(project->history, project->history + 1, (HISTORY - 1) * LINE);
        memmove(project->kept, project->kept + 1, (HISTORY - 1) * sizeof(bool));
        project->entries--;
    }
    project->kept[project->entries] = false;
    strcpy(project->history[project->entries++], s);
    project->recall = 0;
}

static bool definition_line(const char *s)
{
    while (*s == ' ') {
        s++;
    }
    return upper(s[0]) == 'T' && upper(s[1]) == 'O' && (s[2] == ' ' || s[2] == '\t');
}

static void remember_definition(const char *s)
{
    Editor *ed = &project->editor;
    char name[LINE];
    while (*s == ' ') {
        s++;
    }
    const char *p = s + 2;
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    int n = 0;
    while ((*p && *p != ' ' && *p != '\t' && *p != '\n')) {
        name[n++] = *p++;
    }
    name[n] = 0;
    Value body;
    collect();
    if (!install(ed->code, true, &body)) {
        return;
    }
    int i = find_proc(word(name));
    int a = strlen(ed->code), b = a;
    if (i >= 0) {
        Procedure *proc = &world->proc[i];
        a = line_start(proc->start - 1);
        b = line_start(proc->end);
    }
    if (strlen(ed->code) - (b - a) + strlen(s) + 2 > SOURCE) {
        fail("The editor is full.");
        return;
    }
    strcpy(listing, ed->code);
    listing[a] = 0;
    if (a && listing[a - 1] != '\n') {
        strcat(listing, "\n");
    }
    strcat(listing, s);
    strcat(listing, "\n");
    strcat(listing, ed->code + b);
    collect();
    if (install(listing, true, &body)) {
        ed->point = 0;
        ed->anchor = strlen(ed->code);
        replace_text(listing);
        world->program = vm.origin;
        message("I know that word now. Give it a try!");
    }
}

void finish_run(void)
{
    submitted = false;
    project->art = changed;
    if (vm.error[0]) {
        forget_file();
        if (!vm.prompt && vm.line > 0) {
            change_panel(EDIT);
            edit_error(vm.line - 1);
        }
        say(vm.error, true);
        message(vm.error);
    } else if (vm.prompt && project->draft[0]) {
        if (!file_requested()) {
            remember(project->draft);
            project->unkept = true;
        }
        project->draft[0] = 0;
        project->cursor = 0;
    }
    edited();
    if (learning && !vm.error[0]) {
        coach_check();
    }
    scheduled_file();
    dirty = true;
}

void run(bool step)
{
    if (vm.depth) {
        debug_step();
        vm.step = step;
        vm.paused = !step && !vm.paused;
        pause_sound(vm.paused);
        dirty = true;
        return;
    }
    bool prompt = panel == DRAW && project->draft[0];
    char *s = prompt ? project->draft : project->editor.code;
    if (!*s) {
        message("Type FD 100 or try the Book.");
        return;
    }
    if (learning) {
        solved = false;
    }
    vm.error[0] = 0;
    if (prompt && incomplete(s)) {
        if (strlen(s) < LINE - 1) {
            strcat(s, "\n");
            project->cursor = strlen(s);
            message("More? Finish with ] or END. Esc cancels.");
        } else {
            message("Use the editor for longer programs.");
        }
        return;
    }
    change_panel(DRAW);
    if (prompt && definition_line(s)) {
        remember_definition(s);
        if (vm.error[0]) {
            message(vm.error);
        } else {
            s[0] = 0;
            project->cursor = 0;
        }
        return;
    }
    if (prompt) {
        say(s, true);
    }
    edited();
    debug_step();
    forget_file();
    execute(s, prompt, step);
    submitted = true;
    last_tick = TimeMs();
    /* Include the first movement in the first published frame. */
    last_move = last_tick - 55;
    if (!vm.depth) {
        finish_run();
    }
}

int read_key(void)
{
    int c = keys[0];
    memmove(keys, keys + 1, --key_count);
    return c;
}

void type_answer(int c)
{
    if (!vm.waiting) {
        if (key_count < (int)sizeof keys) {
            keys[key_count++] = c;
        }
        return;
    }
    int n = strlen(answer);
    if (vm.waiting == LETTER) {
        answer[0] = c;
        answer[1] = 0;
        resume_read();
    } else if (c == '\n' || c == '\r') {
        say(answer, true);
        resume_read();
    } else if (c == 8 && n) {
        answer[n - 1] = 0;
    } else if (c >= 32 && c < 127 && n < LINE - 1) {
        answer[n] = c;
        answer[n + 1] = 0;
    }
}

void stop_run(void)
{
    abandon_run();
    project->art = changed;
    edited();
    message("Stopped. Your drawing is safe.");
}

void tick(void)
{
    if (!submitted) {
        return;
    }
    uint32_t now = TimeMs(), elapsed = now - last_tick;
    last_tick = now;
    if (vm.paused || vm.waiting) {
        return;
    }
    if (vm.delay) {
        if (elapsed < vm.delay) {
            vm.delay -= elapsed;
            return;
        }
        vm.delay = 0;
        silence();
        if (vm.step) {
            vm.paused = true;
            dirty = true;
            return;
        }
    }
    advance();
    if (motion.kind) {
        if (speed < 2 && now - last_move < 55) {
            return;
        }
        last_move = now;
        move_step(speed == 0 ? 5 : speed == 1 ? 15 : sheet->t.size > 4 ? 16 : 512);
        if (!motion.kind && !vm.paused) {
            advance();
        }
    }
    if (vm.delay) {
        last_tick = TimeMs();
    }
    if (!vm.depth) {
        finish_run();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
