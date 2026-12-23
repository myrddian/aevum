/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The scan of /SYS/CLASSES, which fills the class registry (registry.HC) from its files. It reads
// the first GUI_CLASSES_MAX .CLS files in name order. A file that does not read or parse gives no
// class, and nor does any file of a class name that two of them claim.

#define CLASS_DIR "/SYS/CLASSES"
#define CLASS_LIST_BYTES 16384 // DirList's lines for more than 390 files of the longest names

static GuiClassInfo class_table[GUI_CLASSES_MAX];
static I32 class_count;
static Bool class_twice[GUI_CLASSES_MAX]; // during a scan: the class's name is claimed twice
static U8 class_text[GUI_CLASS_FILE_MAX + 1];
static U8 class_problem[GUI_CMDLINE_MAX + 1]; // a scan's first problem, for the bar

static U0 ClassProblem(U8 *what, U8 *name)
{
    if (!class_problem[0]) {
        strcpy(class_problem, what);
        strcat(class_problem, name);
    }
}

// Logs file, and offers the bar its name after what.
static U0 ClassDuplicate(U8 *what, U8 *file)
{
    "GUI class error %s: duplicate\n", file;
    ClassProblem(what, file);
}

// A problem of the folder as a whole, for the log and the bar.
static U0 ClassFolder(U8 *what, U8 *name)
{
    "GUI class error: %s%s\n", what, name;
    ClassProblem(what, name);
}

// The order of two file names, compared without case.
static I32 ClassOrder(U8 *a, U8 *b)
{
    while (*a && CompleteLower(*a) == CompleteLower(*b)) {
        a++;
        b++;
    }
    return CompleteLower(*a) - CompleteLower(*b);
}

// Puts name among the count first names, sorted, and returns the new count. The last name in order
// drops out of a full array.
static I32 ClassInsert(U8 **files, I32 count, U8 *name)
{
    I32 at = count;

    while (at > 0 && ClassOrder(name, files[at - 1]) < 0) {
        if (at < GUI_CLASSES_MAX) {
            files[at] = files[at - 1];
        }
        at--;
    }
    if (at < GUI_CLASSES_MAX) {
        files[at] = name;
    }
    return count < GUI_CLASSES_MAX ? count + 1 : count;
}

// The .CLS files among DirList's lines in list, which are ended in place. Returns how many there
// are, though files holds no more than GUI_CLASSES_MAX of them.
static I32 ClassCollect(U8 *list, U8 **files)
{
    U8 *end;
    I32 length;
    I32 kept = 0;
    I32 found = 0;

    while (*list) {
        end = strchr(list, '\n');
        *end = 0;
        length = end - list;
        if (length >= 4 && CompleteSame(end - 4, ".cls", 4)) { // a folder's line ends in /
            kept = ClassInsert(files, kept, list);
            found++;
        }
        list = end + 1;
    }
    return found;
}

// The class that the file name describes, into out. A file that gives none is logged with its line:
// 0 when it could not be read or is too long, -1 for the file as a whole.
static Bool ClassRead(U8 *name, GuiClassInfo *out)
{
    U8 path[GUI_PATH_MAX];
    I32 size;
    I32 line = 0;

    strcpy(path, CLASS_DIR);
    strcat(path, "/");
    strcat(path, name);
    size = FileRead(path, class_text, GUI_CLASS_FILE_MAX);
    if (size >= 0 && size <= GUI_CLASS_FILE_MAX) {
        class_text[size] = 0;
        line = strlen(class_text) == size ? ClassParse(out, class_text) : -1;
        if (line == 0) {
            return true;
        }
    }
    "GUI class error %s:%d\n", name, line;
    ClassProblem("Bad class file ", name);
    return false;
}

// Marks the class just read, number i, and the earlier one of its name, if there is one. names
// holds the classes' file names.
static U0 ClassTwin(U8 **names, I32 i)
{
    I32 j;

    class_twice[i] = false;
    for (j = 0; j < i; j++) {
        if (strcmp(class_table[j].name, class_table[i].name) == 0) {
            if (!class_twice[j]) {
                class_twice[j] = true;
                ClassDuplicate("Bad class file ", names[j]);
            }
            class_twice[i] = true;
            ClassDuplicate("Bad class file ", names[i]);
            return;
        }
    }
}

// Whether the comma list files holds the suffix of length bytes.
static Bool ClassHasSuffix(U8 *files, U8 *suffix, I32 length)
{
    U8 *end;
    I32 n;

    while (*files) {
        end = strchr(files, ',');
        n = end ? end - files : strlen(files);
        if (n == length && strncmp(files, suffix, n) == 0) {
            return true;
        }
        files += end ? n + 1 : n;
    }
    return false;
}

// Takes from class i the suffixes that an earlier class holds. file is its file's name.
static U0 ClassSuffixes(I32 i, U8 *file)
{
    U8 kept[32];
    U8 *at = class_table[i].files;
    I32 used = 0;
    I32 n;
    I32 j;
    Bool lost = false;
    Bool taken;

    memset(kept, 0, sizeof(kept));
    while (*at) {
        for (n = 0; at[n] && at[n] != ','; n++) {
        }
        taken = false;
        for (j = 0; j < i; j++) {
            taken = taken || ClassHasSuffix(class_table[j].files, at, n);
        }
        if (taken) {
            lost = true;
        } else {
            if (used) {
                kept[used++] = ',';
            }
            memcpy(kept + used, at, n);
            used += n;
        }
        at += at[n] ? n + 1 : n;
    }
    if (lost) {
        memcpy(class_table[i].files, kept, sizeof(kept));
        ClassDuplicate("Suffix taken: ", file);
    }
}

// Fills the table from the count files, in their order.
static U0 ClassesRead(U8 **files, I32 count)
{
    U8 *names[GUI_CLASSES_MAX]; // the file of each class in the table
    I32 i;
    I32 kept = 0;

    for (i = 0; i < count; i++) {
        if (ClassRead(files[i], &class_table[class_count])) {
            names[class_count] = files[i];
            ClassTwin(names, class_count);
            class_count++;
        }
    }
    for (i = 0; i < class_count; i++) {
        if (!class_twice[i]) {
            if (kept != i) {
                memcpy(&class_table[kept], &class_table[i], sizeof(GuiClassInfo));
                names[kept] = names[i];
            }
            kept++;
        }
    }
    class_count = kept;
    for (i = 0; i < class_count; i++) {
        ClassSuffixes(i, names[i]);
    }
}

// Reports what is wrong with the folder as a whole: listed is DirList's result and found the number
// of .CLS files. A missing folder is an empty one.
static U0 ClassesCheck(I32 listed, I32 found)
{
    // A folder whose list does not fit is over the limit too, and none of it is read.
    if (found > GUI_CLASSES_MAX || listed == KERR_NO_SPACE) {
        ClassFolder("Over 64 classes", "");
    } else if (listed < 0 && listed != KERR_NOT_FOUND) {
        "GUI class error: %s %d\n", CLASS_DIR, listed;
        ClassProblem("Cannot read ", CLASS_DIR);
    } else if (class_count == 0) {
        ClassFolder("No classes in ", CLASS_DIR);
    }
}

// Reads the folder again, and shows the first problem, if there is one, in the bar.
static U0 ClassesLoad(class GuiState *g)
{
    U8 *files[GUI_CLASSES_MAX];
    U8 *list = malloc(CLASS_LIST_BYTES);
    I32 found = 0;
    I32 listed;

    memset(class_table, 0, sizeof(class_table));
    class_count = 0;
    class_problem[0] = 0;
    if (list) {
        listed = DirList(CLASS_DIR, list, CLASS_LIST_BYTES);
        if (listed >= 0) {
            found = ClassCollect(list, files);
            ClassesRead(files, found < GUI_CLASSES_MAX ? found : GUI_CLASSES_MAX);
        }
        free(list);
        ClassesCheck(listed, found);
    } else {
        ClassFolder("No memory to read ", CLASS_DIR);
    }
    if (class_problem[0]) {
        CmdlineMessage(g, class_problem, "");
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
