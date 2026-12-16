/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Theme files (GUI plan G2, Global Constraints): /SYS/THEMES/NAME.THM is plain text, one key=value
// a line, with # comments. Lines are split at 0A and lose a 0D and spaces at their end, as the
// kernel reads /SYS/BOOT.CFG. A missing key keeps the built-in Workstation value. A file that
// cannot be read, or any line that is not a known key with a valid value, gives the built-in
// Workstation theme whole, so the screen is never unreadable (Review Focus 4), and logs
// `GUI theme error NAME.THM:LINE` on console 1, LINE 0 for a file that cannot be read.
// role.NAME=INDEX keys give the toolkit roles that clients read with GUI_THEME_GET; a missing one
// follows the frame roles instead (ThemeKitDerive).

#define THEME_FILE_MAX 8192
#define THEME_ROLES 11

static U8 theme_text[THEME_FILE_MAX + 1];

static U8 *theme_roles[THEME_ROLES] = {
    "desktop", "bar", "bar_text", "icon", "icon_back", "title", "title_text", "body", "cmdline",
    "accent", "cursor",
};

// Workstation (ADR 0014): black ink on white paper, bars and focus in inverse video.
static U8 work_roles[THEME_ROLES] = { 15, 0, 15, 15, 0, 15, 0, 15, 0, 0, 0 };
static U8 work_textmap[THEME_COLOURS] = { 15, 15, 15, 15, 15, 15, 15, 0, 15, 0, 0, 0, 0, 0, 0, 0 };

static U8 *ThemeRole(class Theme *t, I32 i)
{
    switch (i) {
    case 0:
        return &t->desktop;
    case 1:
        return &t->bar;
    case 2:
        return &t->bar_text;
    case 3:
        return &t->icon;
    case 4:
        return &t->icon_back;
    case 5:
        return &t->title;
    case 6:
        return &t->title_text;
    case 7:
        return &t->body;
    case 8:
        return &t->cmdline;
    case 9:
        return &t->accent;
    }
    return &t->cursor;
}

// role.NAME keys, in LIBKIT's KIT_ROLE_* order.
static U8 *theme_kit_roles[THEME_KIT_ROLES] = {
    "ink", "face", "light", "dark", "bar", "chip", "pane", "pane_ink", "select", "select_ink",
    "status", "status_ink", "error", "go", "stop", "accent",
};

// The toolkit roles the file did not give, from the frame roles, as today's chrome draws: faces,
// bars and the status strip in the bar colour with its text as ink and bevel edges, panes in the
// body colour with text attribute 07's ink, and the coloured commands in the accent.
static U0 ThemeKitDerive(class Theme *t)
{
    U8 derived[THEME_KIT_ROLES];
    I32 i;

    derived[0] = t->bar_text;
    derived[1] = t->bar;
    derived[2] = t->bar_text;
    derived[3] = t->bar_text;
    derived[4] = t->bar;
    derived[5] = t->bar;
    derived[6] = t->body;
    derived[7] = t->textmap[7];
    derived[8] = t->bar;
    derived[9] = t->bar_text;
    derived[10] = t->bar;
    derived[11] = t->bar_text;
    for (i = 12; i < THEME_KIT_ROLES; i++) {
        derived[i] = t->accent;
    }
    for (i = 0; i < THEME_KIT_ROLES; i++) {
        if (!(t->kit_set & 1 << i)) {
            t->kit[i] = derived[i];
        }
    }
}

// The built-in Workstation theme: palette entries 0 to 7 black and 8 to 15 white.
static U0 ThemeDefault(class Theme *t)
{
    I32 i;

    memset(t, 0, sizeof(*t));
    strcpy(t->name, "WORK");
    for (i = 0; i < THEME_COLOURS; i++) {
        t->palette[i] = i < 8 ? 0x000000 : 0xFFFFFF;
        t->textmap[i] = work_textmap[i];
    }
    for (i = 0; i < THEME_ROLES; i++) {
        *ThemeRole(t, i) = work_roles[i];
    }
    ThemeKitDerive(t);
}

static I32 HexDigit(U8 c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

// The next word of *text, which ends at a space or the end: its start, with *length set and
// *text moved past it and the spaces after it, or NULL when no word is left.
static U8 *NextWord(U8 **text, I32 *length)
{
    U8 *start = *text;
    U8 *end;

    while (*start == ' ') {
        start++;
    }
    end = start;
    while (*end && *end != ' ') {
        end++;
    }
    *length = end - start;
    *text = end;
    return *length > 0 ? start : NULL;
}

// count words of exactly 6 hex digits into out.
static Bool ParsePalette(U8 *value, U32 *out, I32 count)
{
    I32 i;
    I32 j;
    I32 length;
    U8 *word;

    for (i = 0; i < count; i++) {
        word = NextWord(&value, &length);
        if (word == NULL || length != 6) {
            return false;
        }
        out[i] = 0;
        for (j = 0; j < 6; j++) {
            if (HexDigit(word[j]) < 0) {
                return false;
            }
            out[i] = out[i] << 4 | HexDigit(word[j]);
        }
    }
    return NextWord(&value, &length) == NULL;
}

// count palette indices, each decimal 0 to 15, into out.
static Bool ParseIndices(U8 *value, U8 *out, I32 count)
{
    I32 i;
    I32 length;
    U8 *word;

    for (i = 0; i < count; i++) {
        word = NextWord(&value, &length);
        if (word == NULL || length > 2 || word[0] < '0' || word[0] > '9') {
            return false;
        }
        out[i] = word[0] - '0';
        if (length == 2) {
            if (word[1] < '0' || word[1] > '9') {
                return false;
            }
            out[i] = out[i] * 10 + word[1] - '0';
        }
        if (out[i] >= THEME_COLOURS) {
            return false;
        }
    }
    return NextWord(&value, &length) == NULL;
}

// role.NAME=INDEX: a known toolkit role and one decimal index, 0 to 15 or 64 to 95.
static Bool ParseKitRole(class Theme *t, U8 *name, U8 *value)
{
    I32 i;
    I32 digits;
    I32 rest;
    I32 index = 0;
    U8 *word = NextWord(&value, &digits);

    if (word == NULL || digits > 2 || NextWord(&value, &rest) != NULL) {
        return false;
    }
    for (i = 0; i < digits; i++) {
        if (word[i] < '0' || word[i] > '9') {
            return false;
        }
        index = index * 10 + word[i] - '0';
    }
    if (index >= THEME_COLOURS && (index < 64 || index > 95)) {
        return false;
    }
    for (i = 0; i < THEME_KIT_ROLES; i++) {
        if (strcmp(name, theme_kit_roles[i]) == 0) {
            t->kit[i] = index;
            t->kit_set |= 1 << i;
            return true;
        }
    }
    return false;
}

// icon.NAME=8 words of 8 characters, # for a set pixel and . for a clear one.
static Bool ParseIcon(class Theme *t, U8 *name, U8 *value)
{
    class ThemeIcon *icon;
    I32 row;
    I32 column;
    I32 length;
    U8 *word;

    if (strlen(name) == 0 || strlen(name) > THEME_ICON_NAME_MAX ||
        t->icon_count >= THEME_ICONS_MAX) {
        return false;
    }
    icon = &t->icons[t->icon_count];
    strcpy(icon->name, name);
    for (row = 0; row < THEME_ICON_ROWS; row++) {
        word = NextWord(&value, &length);
        if (word == NULL || length != 8) {
            return false;
        }
        icon->rows[row] = 0;
        for (column = 0; column < 8; column++) {
            if (word[column] != '#' && word[column] != '.') {
                return false;
            }
            icon->rows[row] = icon->rows[row] << 1 | (word[column] == '#');
        }
    }
    t->icon_count++;
    return NextWord(&value, &length) == NULL;
}

// One key=value into t: whether the key is known and its value valid.
static Bool ThemeKey(class Theme *t, U8 *key, U8 *value)
{
    I32 i;

    for (i = 0; i < THEME_ROLES; i++) {
        if (strcmp(key, theme_roles[i]) == 0) {
            return ParseIndices(value, ThemeRole(t, i), 1);
        }
    }
    if (strcmp(key, "name") == 0) {
        if (strlen(value) == 0 || strlen(value) > GUI_NAME_MAX || strchr(value, ' ')) {
            return false;
        }
        strcpy(t->name, value);
        return true;
    }
    if (strcmp(key, "palette") == 0) {
        return ParsePalette(value, t->palette, THEME_COLOURS);
    }
    if (strcmp(key, "textmap") == 0) {
        return ParseIndices(value, t->textmap, THEME_COLOURS);
    }
    if (strcmp(key, "border") == 0) {
        t->round = strcmp(value, "round") == 0;
        return t->round || strcmp(value, "line") == 0;
    }
    if (strcmp(key, "labels") == 0) {
        t->upper = strcmp(value, "upper") == 0;
        return t->upper || strcmp(value, "as-is") == 0;
    }
    if (strcmp(key, "font") == 0) {
        t->large = strcmp(value, "large") == 0;
        return t->large || strcmp(value, "normal") == 0;
    }
    if (strncmp(key, "role.", 5) == 0) {
        return ParseKitRole(t, key + 5, value);
    }
    return strncmp(key, "icon.", 5) == 0 && ParseIcon(t, key + 5, value);
}

// One line, ended in place: blank and comment lines pass, others must be a valid key=value.
static Bool ThemeLine(class Theme *t, U8 *line)
{
    I32 length = strlen(line);
    U8 *equals;

    while (length > 0 && (line[length - 1] == '\r' || line[length - 1] == ' ')) {
        line[--length] = 0;
    }
    while (*line == ' ') {
        line++;
    }
    if (*line == 0 || *line == '#') {
        return true;
    }
    equals = strchr(line, '=');
    if (equals == NULL) {
        return false;
    }
    *equals = 0;
    return ThemeKey(t, line, equals + 1);
}

// The number of the first bad line of the text, or 0 when every line is good.
static I32 ThemeParse(class Theme *t, U8 *text)
{
    I32 number = 1;
    U8 *end;

    while (*text) {
        end = strchr(text, '\n');
        if (end) {
            *end = 0;
        }
        if (!ThemeLine(t, text)) {
            return number;
        }
        if (end == NULL) {
            break;
        }
        text = end + 1;
        number++;
    }
    return 0;
}

// Loads /SYS/THEMES/<name>.THM into t: 0, or -1 with the built-in Workstation theme in t after
// logging the bad line. The name starts as the file's, so a file without a name key keeps it.
static I32 ThemeLoad(U8 *name, class Theme *t)
{
    U8 path[GUI_PATH_MAX];
    I32 size;
    I32 bad = 0;

    ThemeDefault(t);
    if (strlen(name) > GUI_NAME_MAX - 4) {
        "GUI theme error %s.THM:0\n", name;
        return -1;
    }
    strcpy(t->name, name);
    strcpy(path, "/SYS/THEMES/");
    strcat(path, name);
    strcat(path, ".THM");
    size = FileRead(path, theme_text, THEME_FILE_MAX);
    if (size >= 0 && size <= THEME_FILE_MAX) {
        theme_text[size] = 0;
        bad = ThemeParse(t, theme_text);
    }
    if (size < 0 || size > THEME_FILE_MAX || bad != 0) {
        "GUI theme error %s.THM:%d\n", name, size < 0 || size > THEME_FILE_MAX ? 0 : bad;
        ThemeDefault(t);
        return -1;
    }
    ThemeKitDerive(t);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
