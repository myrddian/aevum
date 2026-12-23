/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// /SYS/BOOT.CFG's lines for the GUI (GUI plan G2): USER=, THEME=, BENCH= (bench.HC) and TERM=
// (term_open.HC), and whether there is a SERVICE= (registry.HC), read by the kernel's line rules.

#define GUI_CONFIG "/SYS/BOOT.CFG"
#define GUI_CONFIG_MAX 512
#define GUI_DEFAULT_USER "USER"
#define GUI_DEFAULT_THEME "WORK"
#define GUI_BENCH_MAX 12

static U8 gui_config[GUI_CONFIG_MAX + 1];
static Bool term_on; // TERM=ON: console windows open as TERM (term_open.HC); off when not given
static Bool service_named; // SERVICE= has a value: the kernel runs the object server beside the GUI

// The value of the first line of /SYS/BOOT.CFG that begins with key, by the kernel's line rules
// (spec/abi/kernel-v1.md#session): only the first 512 bytes, lines split at 0A, each losing 0D and
// spaces at its end. Returns where it is in text and its length in size, or NULL for no such line.
static U8 *ConfigLine(U8 *text, U8 *key, I32 *size)
{
    I32 key_length = strlen(key);
    I32 length;
    U8 *end;

    while (*text) {
        end = strchr(text, '\n');
        length = end ? end - text : strlen(text);
        while (length > 0 && (text[length - 1] == '\r' || text[length - 1] == ' ')) {
            length--;
        }
        if (length >= key_length && strncmp(text, key, key_length) == 0) {
            *size = length - key_length;
            return text + key_length;
        }
        if (end == NULL) {
            break;
        }
        text = end + 1;
    }
    return NULL;
}

// Copies key's value to out and returns true when it is 1 to max bytes with no / . or space in it;
// otherwise out is left alone.
static Bool ConfigValue(U8 *text, U8 *key, U8 *out, I32 max)
{
    I32 length;
    U8 *value = ConfigLine(text, key, &length);

    if (value == NULL || length < 1 || length > max || memchr(value, '/', length) ||
        memchr(value, '.', length) || memchr(value, ' ', length)) {
        return false;
    }
    memcpy(out, value, length);
    out[length] = 0;
    return true;
}

// Reads USER= and THEME= into user and theme, which keep their defaults when not given,
// BENCH= (bench.HC) into bench, which is left empty when not given, TERM= into term_on and SERVICE= into service_named.
static U0 ConfigRead(U8 *user, U8 *theme, U8 *bench)
{
    I32 size = FileRead(GUI_CONFIG, gui_config, GUI_CONFIG_MAX);

    strcpy(user, GUI_DEFAULT_USER);
    strcpy(theme, GUI_DEFAULT_THEME);
    bench[0] = 0;
    if (size < 0) {
        return;
    }
    gui_config[size < GUI_CONFIG_MAX ? size : GUI_CONFIG_MAX] = 0;
    ConfigValue(gui_config, "USER=", user, GUI_NAME_MAX);
    ConfigValue(gui_config, "THEME=", theme, GUI_NAME_MAX - 4);
    ConfigValue(gui_config, "BENCH=", bench, GUI_BENCH_MAX);
    U8 mode[4];
    term_on = ConfigValue(gui_config, "TERM=", mode, 3) && !strcmp(mode, "ON");
    I32 length;
    service_named = ConfigLine(gui_config, "SERVICE=", &length) && length > 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
