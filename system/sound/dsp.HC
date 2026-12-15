// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cons32_snd.h>
#include <cons32_dsp.h>
#include <kernel.h>
#include <stdlib.h>

static Bool Match(const U8 *arg, const U8 *name)
{
    while (*arg && *name) {
        U8 c = *arg++;
        if (c >= 'a' && c <= 'z') {
            c = c - 'a' + 'A';
        }
        if (c != *name++) {
            return false;
        }
    }
    return *arg == *name;
}

static I32 Error(I32 status)
{
    if (status == CONS32_DEVICE_FAULT_UNAVAILABLE) {
        "DSP unavailable on this machine or kernel.\n";
    } else if (status == CONS32_DEVICE_BUSY) {
        "Sound device busy.\n";
    } else if (status == CONS32_DEVICE_INVALID) {
        "Invalid DSP image.\n";
    } else if (status == CONS32_DEVICE_LOST) {
        "The installed patch changed.\n";
    } else {
        "DSP operation failed (%d).\n", status;
    }
    return 1;
}

static U0 Describe(U32 id, U32 shape)
{
    U32 voices = ((shape >> 8) & 31) + 1;
    U32 length = (shape & 255) + 1;
    U32 control = ((shape >> 16) & 255) * 4;
    U32 fx = ((shape >> 24) & 127) * 4;
    U32 issues = voices * length + control + fx;
    U32 overhead = (control ? 8 : 0) + (fx ? 8 : 0);

    "Patch %08x  format %u  voices %u  body %u\n", id, (shape >> 31) + 1, voices, length;
    "Control %u  effects %u  issues %u  spare %u/1280\n",
        control, fx, issues, 1280 - issues - overhead;
}

static I32 Info()
{
    SndDspInfo info;
    I32 result = snd_dsp_info(&info);
    if (result) {
        return Error(result);
    }
    "DSP v%u  44100 Hz  generation %u\n", info.version & 255, info.generation;
    if (info.generation) {
        Describe(info.patch_id, info.shape);
    } else {
        "No DSP patch installed.\n";
    }
    "State %u  last issues %u  peak %u  fault %08x\n", info.status & DSP_STATE,
        info.cost & 2047, info.cost >> 16, info.fault;
    return 0;
}

static I32 File(const U8 *path, Bool load)
{
    I32 bytes = FileSize(path);
    U32 *file;
    I32 status;
    SndDspInfo info;

    if (bytes < 0) {
        "Cannot open %s.\n", path;
        return 1;
    }
    if (bytes != SND_DSP_V1_BYTES && bytes != SND_DSP_V2_BYTES) {
        return Error(CONS32_DEVICE_INVALID);
    }
    file = malloc(bytes);
    if (!file || FileRead(path, (U8 *)file, bytes) != bytes) {
        "Cannot read %s.\n", path;
        free(file);
        return 1;
    }
    if (load) {
        status = snd_dsp_load(file, bytes);
        if (!status) {
            status = snd_dsp_info(&info);
            if (!status) {
                "Installed DSP generation %u.\n", info.generation;
            }
            I32 end = snd_shutdown();
            if (!status) {
                status = end;
            }
        }
    } else {
        status = snd_dsp_validate(file, bytes);
    }
    if (!status) {
        Describe(file[2], file[3]);
    }
    free(file);
    return status ? Error(status) : 0;
}

static I32 PlayOrDrop(Bool play)
{
    SndDspInfo info;
    I32 status = snd_dsp_info(&info);
    if (status) {
        return Error(status);
    }
    if (!info.generation) {
        "No DSP patch installed.\n";
        return 1;
    }
    status = snd_init();
    if (status) {
        return Error(status);
    }
    if (play) {
        status = snd_dsp_play(info.patch_id, info.generation);
        if (!status) {
            snd_set_master(255, 255);
            "Playing generation %u. Press Q or Ctrl-C to stop.\n", info.generation;
            for (;;) {
                if (KeyAvail()) {
                    I32 key = GetChar();
                    if (key == 'Q' || key == 'q' || key == 3) {
                        break;
                    }
                }
                if ((*CONS32_DSP_STATUS & DSP_STATE) != DSP_RUNNING) {
                    "DSP stopped. Fault %08x.\n", *CONS32_DSP_FAULT;
                    status = CONS32_DEVICE_IO;
                    break;
                }
                TaskSleep(10);
            }
        }
    } else {
        status = snd_dsp_drop();
        if (!status) {
            "DSP patch dropped.\n";
        }
    }
    I32 end = snd_shutdown();
    if (status) {
        return Error(status);
    }
    return end ? Error(end) : 0;
}

I32 main(I32 argc, U8 **argv)
{
    if (argc == 2) {
        if (Match(argv[1], "INFO")) {
            return Info();
        }
        if (Match(argv[1], "PLAY") || Match(argv[1], "DROP")) {
            return PlayOrDrop(Match(argv[1], "PLAY"));
        }
    } else if (argc == 3 && (Match(argv[1], "LOAD") || Match(argv[1], "INFO"))) {
        return File(argv[2], Match(argv[1], "LOAD"));
    }
    "usage: dsp info [file] | load file | play | drop\n";
    return 1;
}
