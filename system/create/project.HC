/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

static U32 source_stamp, world_stamp, built_stamp, play_stamp;
static U8 cells[18][160];

static Bool ReadSource(const U8 *from)
{
    if (FileSize(from) > LIMIT) {
        return false;
    }
    length = FileRead(from, source, LIMIT);
    if (length < 0 || length > LIMIT) {
        return false;
    }
    for (I32 i = 0; i < length; i++) {
        U8 ch = source[i];
        if (ch != '\n' && ch != '\t' && (ch < 32 || ch > 126)) {
            return false;
        }
    }
    source[length] = 0;
    strcpy(original, source);
    return true;
}

static const U8 *game_paths[] = {"GAME.C", "GAME.HC", "GAME.LSP"};
static const U8 *game_names[] = {"C", "HC", "LISP"};

// The language of the project in folder, a path that ends in / or "" for the current folder:
// that of its one source, or mode's when it holds none, C without a mode. 0 is C, 1 HolyC32 and
// 2 Lisp; -1 when it holds two sources, a source in another language than mode or mode is none.
static I32 LanguageIn(const U8 *folder, const U8 *mode)
{
    U8 path[48];
    I32 lang = -1;
    for (I32 i = 0; i < 3; i++) {
        strcpy(path, folder);
        strcat(path, game_paths[i]);
        if (FileSize(path) != KERR_NOT_FOUND) {
            if (lang >= 0 || (mode && !Matches(mode, game_names[i]))) {
                return -1;
            }
            lang = i;
        }
    }
    if (lang < 0) {
        lang = !mode || Matches(mode, "C") ? 0 : Matches(mode, "HC") ? 1 : Matches(mode, "LISP") ? 2 : -1;
    }
    return lang;
}

static Bool Language(const U8 *mode)
{
    I32 lang = LanguageIn("", mode);
    if (lang < 0) {
        return false;
    }
    code_path = game_paths[lang];
    holy = lang == 1;
    lisp = lang == 2;
    return true;
}

// A project name: 1 to 24 letters, digits, - and _.
static Bool NameValid(const U8 *text)
{
    if (!*text || strlen(text) > 24) {
        return false;
    }
    for (I32 i = 0; text[i]; i++) {
        I32 c = text[i];
        if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
            c != '-' && c != '_') {
            return false;
        }
    }
    return true;
}

// Whether folder, a path that ends in /, holds a file it names.
static Bool Holds(const U8 *folder, const U8 *file)
{
    U8 path[48];
    strcpy(path, folder);
    strcat(path, file);
    return FileSize(path) != KERR_NOT_FOUND;
}

// Whether Project would take name and mode, checked without making anything: a valid name and
// language, and a folder /WORK/name that is missing, holds a source and WORLD.DAT, or holds
// neither a source nor anything built, for the starter. existing asks for a folder with a source.
static Bool ProjectCheck(const U8 *project, const U8 *mode, Bool existing)
{
    U8 folder[48];
    KFileStat stat;
    if (!NameValid(project)) {
        return false;
    }
    strcpy(folder, "/WORK/");
    strcat(folder, project);
    I32 found = FileStat(folder, &stat);
    if (found != KERR_NOT_FOUND && (found || !stat.is_dir)) {
        return false;
    }
    strcat(folder, "/");
    if (LanguageIn(folder, mode) < 0) {
        return false;
    }
    if (found == KERR_NOT_FOUND) {
        return !existing;
    }
    Bool source = Holds(folder, "GAME.C") || Holds(folder, "GAME.HC") || Holds(folder, "GAME.LSP");
    if (source) {
        return Holds(folder, "WORLD.DAT");
    }
    return !existing && !Holds(folder, "WORLD.DAT") && !Holds(folder, "GAME.O") && !Holds(folder, "PLAY");
}

// Opens the project name in /WORK, made with the starter when it is new. The language is checked
// before the folder is made, so a bad mode leaves no empty folder behind.
static Bool Project(const U8 *mode)
{
    KFileStat stat;
    U8 folder[32];
    if (!NameValid(name) || DirChange("/WORK")) {
        return false;
    }
    strcpy(folder, name);
    strcat(folder, "/");
    if (FileStat(name, &stat) == KERR_NOT_FOUND && (LanguageIn(folder, mode) < 0 || DirMake(name))) {
        return false;
    }
    if (DirChange(name) || !Language(mode)) {
        return false;
    }
    I32 result = FileStat(code_path, &stat);
    if (result == KERR_NOT_FOUND && FileSize("WORLD.DAT") == KERR_NOT_FOUND &&
        FileSize("GAME.O") == KERR_NOT_FOUND && FileSize("PLAY") == KERR_NOT_FOUND) {
        Starter();
        changed = true;
        return ReadSource(lisp ? "/DEMO/START.LSP" : "/DEMO/START.C");
    }
    if (result || stat.is_dir || !ReadSource(code_path)) {
        return false;
    }
    source_stamp = stat.stamp;
    if (FileStat("WORLD.DAT", &stat) || !world_load(&world, "WORLD.DAT")) {
        return false;
    }
    world_stamp = stat.stamp;
    return true;
}

static Bool Current(const U8 *path, U32 expected)
{
    KFileStat stat;
    I32 result = FileStat(path, &stat);
    return expected ? !result && stat.stamp == expected : result == KERR_NOT_FOUND;
}

static Bool Modified()
{
    return changed || strcmp(source, original);
}

static Bool Save()
{
    KFileStat stat;
    if (!Current(code_path, source_stamp) || !Current("WORLD.DAT", world_stamp)) {
        notice = "FILES CHANGED   REOPEN";
        return false;
    }
    notice = "SAVE FAILED";
    if (!source_stamp || strcmp(source, original)) {
        if (FileWrite(code_path, source, length) || FileStat(code_path, &stat)) {
            return false;
        }
        source_stamp = stat.stamp;
        strcpy(original, source);
    }
    if (changed) {
        if (FileWrite("WORLD.DAT", (U8 *)&world, sizeof(world)) || FileStat("WORLD.DAT", &stat)) {
            return false;
        }
        world_stamp = stat.stamp;
        changed = false;
    }
    notice = "PROJECT SAVED";
    return true;
}

// The first child on a new console owns its input. Preserve the launcher's
// foreground task because an icon-launched studio shares it with the compositor,
// which must receive the graphics loan and return events even during play.
// Capture compiler, linker and game diagnostics before freeing the console.
static Bool Tool(const U8 *tool, const U8 *args)
{
    I32 con = ConCreate(80, 18);
    if (con < 0 || ConChildren(con)) {
        if (con >= 0) {
            ConFree(con);
        }
        return false;
    }
    I32 id = TaskRunWith(tool, args, TASK_INTERACTIVE, 0);
    ConChildren(0);
    I32 code = id < 0 ? id : TaskWait(id);
    if (ConCells(con, (U8 *)cells, sizeof(cells)) == sizeof(cells)) {
        for (I32 y = 0; y < 18; y++) {
            for (I32 x = 0; x < 80; x++) {
                U8 c = cells[y][x * 2];
                log_rows[y][x] = c < ' ' ? ' ' : c;
            }
            I32 n = 80;
            while (n && log_rows[y][n - 1] == ' ') {
                n--;
            }
            log_rows[y][n] = 0;
        }
    }
    ConFree(con);
    return code == 0;
}

// Saves, then compiles and links a C or HolyC32 game into PLAY unless PLAY is current. A Lisp game
// is compiled when it runs.
static Bool Compile()
{
    KFileStat stat;
    if (!Save()) {
        return false;
    }
    if (lisp) {
        notice = "SAVED   LISP COMPILES WHEN IT RUNS";
        return true;
    }
    if (built_stamp != source_stamp || !Current("PLAY", play_stamp)) {
        memset(log_rows, 0, sizeof(log_rows));
        if (!Tool("/BIN/CC", holy ? "-HC -o GAME.O GAME.HC" : "-std=c -o GAME.O GAME.C")) {
            build_failed = true;
            notice = "COMPILE FAILED";
            return false;
        }
        if (!Tool("/BIN/LD", "-o PLAY GAME.O /SYS/LIB/CARTMAIN.O /SYS/LIB/CART.O "
                  "/SYS/LIB/LIBSCENE2.O /SYS/LIB/LIBDRAW.O /SYS/LIB/LIBTEXT.O "
                  "/SYS/LIB/LIBGFXCORE.O /SYS/LIB/LIBG2DRV.O /SYS/LIB/LIBSND.O") ||
            FileStat("PLAY", &stat)) {
            build_failed = true;
            notice = "LINK FAILED";
            return false;
        }
        built_stamp = source_stamp;
        play_stamp = stat.stamp;
    }
    notice = "BUILD SUCCEEDED";
    return true;
}

static U0 Build()
{
    if (!Compile()) {
        return;
    }
    if (lisp) {
        memset(log_rows, 0, sizeof(log_rows));
        if (!Tool("/SYS/LIB/LISPCART", NULL)) {
            build_failed = true;
            notice = "LISP ERROR";
        } else {
            notice = "BACK IN STUDIO";
            strcpy(log_rows[0], "GAME.LSP finished.");
        }
        return;
    }
    strcpy(log_rows[0], "Built PLAY. Q or Escape returns to the studio.");
    if (!gui_pixels(kit_window_gui(studio))) {
        return;
    }
    notice = Tool("PLAY", NULL) ? "BACK IN STUDIO" : "GAME EXITED WITH ERROR";
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
