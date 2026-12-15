// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "dsp.h"
#include <stdlib.h>
#include <string.h>

static int usage(void)
{
    fputs("usage: cons32-dsp asm SOURCE -o IMAGE [--map FILE]\n"
          "       cons32-dsp disasm IMAGE [-o SOURCE]\n"
          "       cons32-dsp check IMAGE\n"
          "       cons32-dsp profile IMAGE [--schedule]\n", stderr);
    return 2;
}

static bool read_input(const char *path, bool source, DspImage *img)
{
    FILE *in = fopen(path, "rb");
    if (!in) {
        perror(path);
        return false;
    }
    bool ok = source ? cons32_dsp_assemble(in, img) : cons32_dsp_read(in, img);
    if (fclose(in) != 0) {
        perror(path);
        return false;
    }
    return ok;
}

typedef enum { BINARY, SOURCE, MAP } Output;

static bool write_output(const char *path, Output mode, const DspImage *img)
{
    FILE *out = path ? fopen(path, mode == BINARY ? "wb" : "w") : stdout;
    if (!out) {
        perror(path);
        return false;
    }
    bool ok = true;
    if (mode == BINARY) {
        ok = cons32_dsp_write(out, img);
    } else if (mode == SOURCE) {
        cons32_dsp_source(out, img);
    } else {
        cons32_dsp_map(out, img);
    }
    ok = ok && !ferror(out);
    if (fclose(out) || !ok) {
        fprintf(stderr, "cons32-dsp: failed to write %s\n", path ? path : "stdout");
        return false;
    }
    return true;
}

static int assemble(const char *input, const char *output, const char *map, const DspImage *img)
{
    size_t size = strlen(output) + sizeof ".map";
    char *name = malloc(size);
    if (!name) {
        perror("cons32-dsp");
        return 1;
    }
    if (!map) {
        snprintf(name, size, "%s.map", output);
        map = name;
    }
    int rc = 1;
    if (!strcmp(input, output) || !strcmp(input, map) || !strcmp(output, map)) {
        fputs("cons32-dsp: source, image and map require separate paths\n", stderr);
    } else if (write_output(map, MAP, img) && write_output(output, BINARY, img)) {
        rc = 0;
    }
    free(name);
    return rc;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        return usage();
    }
    DspImage img = {0};
    const char *cmd = argv[1], *input = argv[2];
    bool output = argc >= 5 && !strcmp(argv[3], "-o");
    if (!strcmp(cmd, "asm") && output &&
        (argc == 5 || (argc == 7 && !strcmp(argv[5], "--map")))) {
        if (!read_input(input, true, &img)) {
            return 1;
        }
        return assemble(input, argv[4], argc == 7 ? argv[6] : NULL, &img);
    }
    bool disasm = !strcmp(cmd, "disasm") && (argc == 3 || (argc == 5 && output));
    bool check = !strcmp(cmd, "check") && argc == 3;
    bool profile = !strcmp(cmd, "profile") &&
                   (argc == 3 || (argc == 4 && !strcmp(argv[3], "--schedule")));
    if (!disasm && !check && !profile) {
        return usage();
    }
    if (!read_input(input, false, &img)) {
        return 1;
    }
    if (disasm) {
        if (output && !strcmp(input, argv[4])) {
            return usage();
        }
        return write_output(output ? argv[4] : NULL, SOURCE, &img) ? 0 : 1;
    }
    if (profile) {
        cons32_dsp_profile(&img, argc == 4);
    } else {
        printf("valid C32D revision %u\n", img.version);
    }
    return fflush(stdout) || ferror(stdout) ? 1 : 0;
}
