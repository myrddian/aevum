/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Reads the diagnostic FILE(LINE) or FILE:LINE: at the start of line: the file, of up to 24
// characters, into file, which holds 25, and the line, from 1, into number. Anything else, such as
// a linker line or an error without a line number, is not a diagnostic and gives false.
Bool DiagParse(const U8 *line, U8 *file, I32 *number)
{
    I32 n = 0;
    I32 value = 0;
    I32 digits = 0;
    U8 close;

    while (line[n] && line[n] != ':' && line[n] != '(' && line[n] != ' ') {
        if (n == 24) {
            return false;
        }
        file[n] = line[n];
        n++;
    }
    file[n] = 0;
    close = line[n] == '(' ? ')' : ':';
    if (!n || (line[n] != ':' && line[n] != '(')) {
        return false;
    }
    for (n++; line[n] >= '0' && line[n] <= '9' && digits < 6; n++) {
        value = value * 10 + line[n] - '0';
        digits++;
    }
    if (!digits || line[n] != close || !value) {
        return false;
    }
    *number = value;
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
