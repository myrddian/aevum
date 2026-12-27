/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The scan of /SYS/CLASSES, which fills a class table (../libobj/protocol.h) from its files. It reads
// the first OBJ_CLASSES_MAX .CLS files in name order. A file that does not read or parse gives no
// class, and nor does any file of a class name that two of them claim. Only one scan runs at a time,
// so what it works with is static.

#define CLASS_DIR "/SYS/CLASSES"
#define CLASS_PATH_MAX 64 // the folder, a slash and a name of at most 40 bytes (spec/disk/fat-v3.md)
#define CLASS_LIST_BYTES 16384 // DirList's lines for more than 390 files of the longest names

static Bool class_twice[OBJ_CLASSES_MAX]; // the class's name is claimed twice
static U8 class_text[OBJ_CLASS_FILE_MAX + 1];
static U8 class_list[CLASS_LIST_BYTES];

static U8 ClassLower(U8 c)
{
    return c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c;
}

// Whether the length first bytes of a and b are the same without case.
static Bool ClassSame(U8 *a, U8 *b, I32 length)
{
    I32 i;

    for (i = 0; i < length; i++) {
        if (ClassLower(a[i]) != ClassLower(b[i])) {
            return false;
        }
    }
    return true;
}

// Keeps the scan's first problem. It always fits: what is short and name is a file's or the folder's.
static U0 ClassProblem(ObjClassTable *out, U8 *what, U8 *name)
{
    if (!out->problem[0]) {
        strcpy(out->problem, what);
        strcat(out->problem, name);
    }
}

// Logs file, and offers the table its name after what.
static U0 ClassDuplicate(ObjClassTable *out, U8 *what, U8 *file)
{
    "OBJSERV class error %s: duplicate\n", file;
    ClassProblem(out, what, file);
}

// A problem of the folder as a whole, for the log and the table.
static U0 ClassFolder(ObjClassTable *out, U8 *what, U8 *name)
{
    "OBJSERV class error: %s%s\n", what, name;
    ClassProblem(out, what, name);
}

// The order of two file names, compared without case.
static I32 ClassOrder(U8 *a, U8 *b)
{
    while (*a && ClassLower(*a) == ClassLower(*b)) {
        a++;
        b++;
    }
    return ClassLower(*a) - ClassLower(*b);
}

// Puts name among the count first names, sorted, and returns the new count. The last name in order
// drops out of a full array.
static I32 ClassInsert(U8 **files, I32 count, U8 *name)
{
    I32 at = count;

    while (at > 0 && ClassOrder(name, files[at - 1]) < 0) {
        if (at < OBJ_CLASSES_MAX) {
            files[at] = files[at - 1];
        }
        at--;
    }
    if (at < OBJ_CLASSES_MAX) {
        files[at] = name;
    }
    return count < OBJ_CLASSES_MAX ? count + 1 : count;
}

// The .CLS files among DirList's lines in list, which are ended in place. Returns how many there
// are, though files holds no more than OBJ_CLASSES_MAX of them.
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
        if (length >= 4 && ClassSame(end - 4, ".cls", 4)) { // a folder's line ends in /
            kept = ClassInsert(files, kept, list);
            found++;
        }
        list = end + 1;
    }
    return found;
}

// The class that the file name describes, into the table's next record. A file that gives none is
// logged with its line: 0 when it could not be read or is too long, -1 for the file as a whole.
static Bool ClassRead(ObjClassTable *out, U8 *name)
{
    U8 path[CLASS_PATH_MAX];
    I32 size;
    I32 line = 0;

    strcpy(path, CLASS_DIR);
    strcat(path, "/");
    strcat(path, name);
    size = FileRead(path, class_text, OBJ_CLASS_FILE_MAX);
    if (size >= 0 && size <= OBJ_CLASS_FILE_MAX) {
        class_text[size] = 0;
        line = strlen(class_text) == size ? ClassParse(&out->classes[out->count], class_text) : -1;
        if (line == 0) {
            return true;
        }
    }
    "OBJSERV class error %s:%d\n", name, line;
    ClassProblem(out, "Bad class file ", name);
    return false;
}

// Marks the class just read, number i, and the earlier one of its name, if there is one. names
// holds the classes' file names.
static U0 ClassTwin(ObjClassTable *out, U8 **names, I32 i)
{
    I32 j;

    class_twice[i] = false;
    for (j = 0; j < i; j++) {
        if (strcmp(out->classes[j].name, out->classes[i].name) == 0) {
            if (!class_twice[j]) {
                class_twice[j] = true;
                ClassDuplicate(out, "Bad class file ", names[j]);
            }
            class_twice[i] = true;
            ClassDuplicate(out, "Bad class file ", names[i]);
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
static U0 ClassSuffixes(ObjClassTable *out, I32 i, U8 *file)
{
    U8 kept[32];
    U8 *at = out->classes[i].files;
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
            taken = taken || ClassHasSuffix(out->classes[j].files, at, n);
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
        memcpy(out->classes[i].files, kept, sizeof(kept));
        ClassDuplicate(out, "Suffix taken: ", file);
    }
}

// Fills the table from the count files, in their order.
static U0 ClassesRead(ObjClassTable *out, U8 **files, I32 count)
{
    U8 *names[OBJ_CLASSES_MAX]; // the file of each class in the table
    I32 i;
    I32 kept = 0;

    for (i = 0; i < count; i++) {
        if (ClassRead(out, files[i])) {
            names[out->count] = files[i];
            ClassTwin(out, names, out->count);
            out->count++;
        }
    }
    for (i = 0; i < out->count; i++) {
        if (!class_twice[i]) {
            if (kept != i) {
                memcpy(&out->classes[kept], &out->classes[i], sizeof(ObjClassInfo));
                names[kept] = names[i];
            }
            kept++;
        }
    }
    memset(&out->classes[kept], 0, (OBJ_CLASSES_MAX - kept) * sizeof(ObjClassInfo));
    out->count = kept;
    for (i = 0; i < kept; i++) {
        ClassSuffixes(out, i, names[i]);
    }
}

// Reports what is wrong with the folder as a whole: listed is DirList's result and found the number
// of .CLS files. A missing folder is an empty one.
static U0 ClassesCheck(ObjClassTable *out, I32 listed, I32 found)
{
    // A folder whose list does not fit is over the limit too, and none of it is read.
    if (found > OBJ_CLASSES_MAX || listed == KERR_NO_SPACE) {
        ClassFolder(out, "Over 64 classes", "");
    } else if (listed < 0 && listed != KERR_NOT_FOUND) {
        "OBJSERV class error: %s %d\n", CLASS_DIR, listed;
        ClassProblem(out, "Cannot read ", CLASS_DIR);
    } else if (out->count == 0) {
        ClassFolder(out, "No classes in ", CLASS_DIR);
    }
}

// Reads the folder into out: the classes, zeroes after them, their count and the first problem.
static U0 ClassesScan(ObjClassTable *out)
{
    U8 *files[OBJ_CLASSES_MAX];
    I32 found = 0;
    I32 listed;

    memset(out, 0, sizeof(*out));
    listed = DirList(CLASS_DIR, class_list, CLASS_LIST_BYTES);
    if (listed >= 0) {
        found = ClassCollect(class_list, files);
        ClassesRead(out, files, found < OBJ_CLASSES_MAX ? found : OBJ_CLASSES_MAX);
    }
    ClassesCheck(out, listed, found);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
