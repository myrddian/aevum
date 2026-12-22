/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Class files (docs/object-server-design.md, The registry): /SYS/CLASSES/NAME.CLS is plain text,
// one KEY=value a line, in any order, with # comments. Lines are split at 0A and lose a 0D and
// spaces at their end, as theme files do. An unknown key, a repeated key, a bad value or a missing
// required key makes the whole file invalid. No value is empty, so a field that is already set
// shows a repeated key. The caller reads at most GUI_CLASS_FILE_MAX bytes and refuses a NUL.

// value into out, a field of size bytes: the key's first use, with 1 to size - 1 printable bytes.
static Bool ClassText(U8 *out, I32 size, U8 *value)
{
    I32 i;
    I32 length = strlen(value);

    if (out[0] || length == 0 || length >= size) {
        return false;
    }
    for (i = 0; i < length; i++) {
        if (value[i] < 32 || value[i] > 126) {
            return false;
        }
    }
    strcpy(out, value);
    return true;
}

static Bool ClassName(U8 *out, U8 *value)
{
    return !strchr(value, ' ') && !strchr(value, ',') && !strchr(value, '/') && ClassText(out, 16, value);
}

// Decimal digits, 1 to 65535.
static Bool ClassVersion(U32 *out, U8 *value)
{
    U32 number = 0;

    if (*out) {
        return false;
    }
    while (*value) {
        if (*value < '0' || *value > '9') {
            return false;
        }
        number = number * 10 + *value - '0';
        if (number > 65535) {
            return false;
        }
        value++;
    }
    *out = number;
    return number > 0;
}

static Bool ClassServer(U32 *out, U8 *value)
{
    if (*out) {
        return false;
    }
    if (strcmp(value, "app") == 0) {
        *out = GUI_SERVER_APP;
    } else if (strcmp(value, "process") == 0) {
        *out = GUI_SERVER_PROCESS;
    } else if (strcmp(value, "program") == 0) {
        *out = GUI_SERVER_PROGRAM;
    } else if (strcmp(value, "desktop") == 0) {
        *out = GUI_SERVER_DESKTOP;
    }
    return *out != 0;
}

static Bool ClassRun(U32 *out, U8 *value)
{
    if (*out) {
        return false;
    }
    if (strcmp(value, "window") == 0) {
        *out = GUI_RUN_WINDOW;
    } else if (strcmp(value, "console") == 0) {
        *out = GUI_RUN_CONSOLE;
    }
    return *out != 0;
}

// CODE: an absolute path. That an app module stays under /SYS/ is checked with the whole file.
static Bool ClassCode(U8 *out, U8 *value)
{
    return value[0] == '/' && ClassText(out, 96, value);
}

// INTERFACES: names of 1 to 15 bytes from a-z and 0-9, with commas between.
static Bool ClassInterfaces(U8 *out, U8 *value)
{
    I32 i;
    I32 length = 0;

    for (i = 0; value[i]; i++) {
        if (value[i] == ',') {
            if (length == 0) {
                return false;
            }
            length = 0;
        } else if ((value[i] >= 'a' && value[i] <= 'z') || (value[i] >= '0' && value[i] <= '9')) {
            length++;
            if (length > 15) {
                return false;
            }
        } else {
            return false;
        }
    }
    return length > 0 && ClassText(out, 64, value);
}

// FILES: suffixes, each a dot and 1 to 7 letters or digits, with commas between. Kept in upper
// case, as the disk's names are compared.
static Bool ClassFiles(U8 *out, U8 *value)
{
    I32 i;
    I32 length = -1; // letters after the suffix's dot, or -1 before the dot

    for (i = 0; value[i]; i++) {
        if (value[i] >= 'a' && value[i] <= 'z') {
            value[i] -= 'a' - 'A';
        }
        if (length < 0) {
            if (value[i] != '.') {
                return false;
            }
            length = 0;
        } else if (value[i] == ',') {
            if (length == 0) {
                return false;
            }
            length = -1;
        } else if ((value[i] >= 'A' && value[i] <= 'Z') || (value[i] >= '0' && value[i] <= '9')) {
            length++;
            if (length > 7) {
                return false;
            }
        } else {
            return false;
        }
    }
    return length > 0 && ClassText(out, 32, value);
}

// One key=value into out: whether the key is known, new and its value valid.
static Bool ClassKey(GuiClassInfo *out, U8 *key, U8 *value)
{
    if (strcmp(key, "CLASS") == 0) {
        return ClassName(out->name, value);
    }
    if (strcmp(key, "VERSION") == 0) {
        return ClassVersion(&out->version, value);
    }
    if (strcmp(key, "SERVER") == 0) {
        return ClassServer(&out->server, value);
    }
    if (strcmp(key, "NAME") == 0) {
        return ClassText(out->label, 32, value);
    }
    if (strcmp(key, "ICON") == 0) {
        return ClassText(out->icon, 16, value);
    }
    if (strcmp(key, "CODE") == 0) {
        return ClassCode(out->code, value);
    }
    if (strcmp(key, "INTERFACES") == 0) {
        return ClassInterfaces(out->interfaces, value);
    }
    if (strcmp(key, "FILES") == 0) {
        return ClassFiles(out->files, value);
    }
    return strcmp(key, "RUN") == 0 && ClassRun(&out->run, value);
}

// One line, ended in place: blank and comment lines pass, others must be a valid key=value.
static Bool ClassLine(GuiClassInfo *out, U8 *line)
{
    I32 length = strlen(line);
    U8 *equals;

    while (length > 0 && (line[length - 1] == '\r' || line[length - 1] == ' ')) {
        line[--length] = 0;
    }
    if (*line == 0 || *line == '#') {
        return true;
    }
    equals = strchr(line, '=');
    if (equals == NULL) {
        return false;
    }
    *equals = 0;
    return ClassKey(out, line, equals + 1);
}

// An app module's path: under /SYS/ with no .. component, which the kernel would resolve to leave it.
static Bool ClassSystemPath(U8 *path)
{
    I32 i;

    if (strncmp(path, "/SYS/", 5) != 0) {
        return false;
    }
    for (i = 4; path[i]; i++) {
        if (path[i] == '/' && path[i + 1] == '.' && path[i + 2] == '.' && (path[i + 3] == '/' || !path[i + 3])) {
            return false;
        }
    }
    return true;
}

// The rules that need the whole file. A program without RUN gets a window.
static Bool ClassWhole(GuiClassInfo *out)
{
    if (!out->name[0] || !out->version || !out->server) {
        return false;
    }
    if (out->server != GUI_SERVER_APP && (!out->label[0] || !out->icon[0])) {
        return false;
    }
    if (out->server == GUI_SERVER_DESKTOP ? out->code[0] != 0 : out->code[0] == 0) {
        return false;
    }
    if (out->server == GUI_SERVER_APP && !ClassSystemPath(out->code)) {
        return false;
    }
    if (out->server != GUI_SERVER_PROGRAM) {
        return out->run == GUI_RUN_NONE;
    }
    if (out->run == GUI_RUN_NONE) {
        out->run = GUI_RUN_WINDOW;
    }
    return true;
}

// Parses the text of a class file into out, ending its lines in place: 0, the number of the first
// bad line, or -1 when every line is valid but the file as a whole is not. out is all zero unless
// the result is 0.
I32 ClassParse(GuiClassInfo *out, U8 *text)
{
    I32 number = 1;
    U8 *end;

    memset(out, 0, sizeof(*out));
    while (*text) {
        end = strchr(text, '\n');
        if (end) {
            *end = 0;
        }
        if (!ClassLine(out, text)) {
            memset(out, 0, sizeof(*out));
            return number;
        }
        if (end == NULL) {
            break;
        }
        text = end + 1;
        number++;
    }
    if (!ClassWhole(out)) {
        memset(out, 0, sizeof(*out));
        return -1;
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
