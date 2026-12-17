/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The studio's dialogs: saving before quitting or leaving the project, naming a new project,
// choosing a project or an import with the file dialog, and the guide. One is up at a time, as
// the window's modal object.
#define PENDING_QUIT 1
#define PENDING_SWITCH 2

static KitObject *prompt, *name_field;
static I32 prompt_then;
static Bool prompt_discard, prompt_enter, switching;
static U8 next_name[25], next_mode[5];

static U0 Proceed(I32 then)
{
    if (then == PENDING_QUIT) {
        quitting = true;
    } else if (then == PENDING_SWITCH) {
        switching = true;
    }
}

static U0 PromptEnd()
{
    kit_destroy(prompt);
    prompt = NULL;
    name_field = NULL;
    control_down = false;
}

static KitObject *LabelOf(const U8 *text)
{
    KitValue v;
    KitObject *label = kit_create("Label", NULL, NULL, 0);

    v.type = KIT_VALUE_TEXT;
    v.text = text;
    kit_set(label, KIT_PROP_TEXT, &v);
    return label;
}

static KitObject *Column()
{
    KitValue v;
    KitObject *stack = kit_create("Stack", NULL, NULL, 0);

    v.type = KIT_VALUE_INT;
    v.number = 1;
    kit_set(stack, KIT_PROP_VERTICAL, &v);
    return stack;
}

static U0 OnSavePrompt(KitObject *dialog, U32 what, I32 command, U0 *owner)
{
    I32 then = prompt_then;

    PromptEnd();
    if (what == KIT_ACTIVATED && Save()) {
        Proceed(then);
    }
    StatusShow(notice);
}

// Discard is a button in the dialog's content. The dialog goes after the click is handled.
static U0 OnDiscard(KitObject *button, U32 what, I32 command, U0 *owner)
{
    if (what == KIT_CLICKED) {
        prompt_discard = true;
    }
}

static KitObject *SaveQuestion()
{
    U8 question[48];
    KitValue v;
    KitObject *content = Column();
    KitObject *row = kit_create("Stack", NULL, NULL, 0);
    KitObject *discard = kit_create("Button", &OnDiscard, NULL, 0);

    strcpy(question, "Save changes to ");
    strcat(question, name);
    strcat(question, "?");
    v.type = KIT_VALUE_TEXT;
    v.text = "Discard";
    kit_set(discard, KIT_PROP_TEXT, &v);
    kit_stack_add(row, discard, 72);
    kit_stack_add(row, LabelOf(""), 0);
    kit_stack_add(content, LabelOf(question), 24);
    kit_stack_add(content, row, 24);
    return content;
}

// Quitting or leaving the project asks first when edits are pending: Save, Discard or Cancel.
U0 AskQuit(I32 then)
{
    if (prompt) {
        return;
    }
    if (!Modified()) {
        Proceed(then);
        return;
    }
    prompt = kit_dialog_open(studio, "Save Changes", SaveQuestion(), "Save", "Cancel");
    if (prompt) {
        prompt->notify = &OnSavePrompt;
        prompt_then = then;
    }
}

// The text of a project name, and a language after a blank, as the command line takes them. It
// must name a project that Project would open (ProjectCheck), with existing one that has a source,
// so that a choice that cannot open is refused before the edits are offered for discarding.
static Bool Target(const U8 *text, Bool existing)
{
    const U8 *blank = strchr(text, ' ');
    I32 n = blank ? (I32)(blank - text) : (I32)strlen(text);

    if (n < 1 || n >= sizeof(next_name) || (blank && strlen(blank + 1) >= sizeof(next_mode))) {
        return false;
    }
    memcpy(next_name, text, n);
    next_name[n] = 0;
    next_mode[0] = 0;
    if (blank) {
        strcpy(next_mode, blank + 1);
    }
    return ProjectCheck(next_name, next_mode[0] ? next_mode : NULL, existing);
}

static U0 Refuse(const U8 *why)
{
    notice = why;
    StatusShow(notice);
}

static U0 OnProjectName(KitObject *dialog, U32 what, I32 command, U0 *owner)
{
    KitValue v;
    Bool named = what == KIT_ACTIVATED && !kit_get(name_field, KIT_PROP_TEXT, &v) && Target(v.text, false);

    PromptEnd();
    if (named) {
        AskQuit(PENDING_SWITCH);
    } else if (what == KIT_ACTIVATED) {
        Refuse("NOT A PROJECT NAME   USE NAME, THEN C, HC OR LISP");
    }
}

// The field takes Enter itself, so its Enter creates the project once the event is over.
static U0 OnNameEnter(KitObject *field, U32 what, I32 command, U0 *owner)
{
    if (what == KIT_ACTIVATED) {
        prompt_enter = true;
    }
}

// The field comes first in the column, which gives its first child the keys.
U0 AskProjectName()
{
    if (prompt) {
        return;
    }
    KitObject *content = Column();
    name_field = kit_create("TextField", &OnNameEnter, NULL, 0);
    kit_stack_add(content, name_field, 24);
    kit_stack_add(content, LabelOf("A name, then c, hc or lisp"), 24);
    prompt = kit_dialog_open(studio, "New Project", content, "Create", "Cancel");
    if (prompt) {
        prompt->notify = &OnProjectName;
    }
}

// A path in /WORK names the project of the folder under /WORK that it lies in.
static Bool FolderTarget(const U8 *path)
{
    U8 folder[25];

    if (strncmp(path, "/WORK/", 6) || !path[6]) {
        return false;
    }
    const U8 *end = strchr(path + 6, '/');
    I32 n = end ? (I32)(end - (path + 6)) : (I32)strlen(path + 6);
    if (n >= sizeof(folder)) {
        return false;
    }
    memcpy(folder, path + 6, n);
    folder[n] = 0;
    return Target(folder, true);
}

static U0 OnProjectFolder(KitObject *dialog, U32 what, I32 command, U0 *owner)
{
    KitValue v;
    Bool chosen = what == KIT_ACTIVATED && !kit_get(dialog, KIT_PROP_TEXT, &v) && FolderTarget(v.text);

    PromptEnd();
    if (chosen) {
        AskQuit(PENDING_SWITCH);
    } else if (what == KIT_ACTIVATED) {
        Refuse("NOT A PROJECT FOLDER   CHOOSE ONE IN /WORK");
    }
}

U0 AskProjectFolder()
{
    if (!prompt) {
        prompt = kit_file_dialog(studio, "Open Project", "/WORK", false, &OnProjectFolder, NULL, 0);
    }
}

// Import kind 0 is tiles, from the selected tile on, 1 a sprite, into the bank of the Sprites view
// last shown, and 2 a score.
static U0 OnImport(KitObject *dialog, U32 what, I32 command, U0 *owner)
{
    KitValue v;

    if (what == KIT_ACTIVATED && !kit_get(dialog, KIT_PROP_TEXT, &v)) {
        Import(command, v.text);
    }
    PromptEnd();
    StatusShow(notice);
}

U0 AskImport(I32 kind, const U8 *title)
{
    if (!prompt) {
        prompt = kit_file_dialog(studio, title, "/WORK", false, &OnImport, NULL, kind);
    }
}

static U0 OnGuide(KitObject *dialog, U32 what, I32 command, U0 *owner)
{
    PromptEnd();
}

U0 ShowGuide()
{
    static const U8 *lines[] = {
        "F5 saves, builds and plays the game.",
        "Q or Escape in the game returns here.",
        "Ctrl+S saves the source and WORLD.DAT.",
        "Double-click a part in the tree to open it.",
        "Project imports art from PIXEL and MUSIC.",
        "Split shows two documents side by side."
    };

    if (prompt) {
        return;
    }
    KitObject *content = Column();
    for (I32 i = 0; i < 6; i++) {
        kit_stack_add(content, LabelOf(lines[i]), 16);
    }
    prompt = kit_dialog_open(studio, "CREATE Guide", content, "OK", NULL);
    if (prompt) {
        prompt->notify = &OnGuide;
    }
}

// Ends a dialog whose choice came from an object inside it, once that object is done with the event.
U0 PromptPending()
{
    if (prompt_enter) {
        prompt_enter = false;
        if (prompt && name_field) {
            OnProjectName(prompt, KIT_ACTIVATED, 0, NULL);
        }
    }
    if (prompt_discard) {
        prompt_discard = false;
        PromptEnd();
        Proceed(prompt_then);
        StudioDamage();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
