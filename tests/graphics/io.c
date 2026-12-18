// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cons32.h>
#include <cons32_draw.h>
#include <cons32_gfxcore.h>
#include <cons32_pp.h>
#include <kernel.h>
#include <string.h>

#define EXPECT(call) do { int err = (call); if (err) { Print("IO %d\n", err); return __LINE__; } } while (0)

static CoreView result;
static CoreBinding binding;
static CoreResource memory;
static uint32_t data[400];

static int setup(CoreContext ctx)
{
    PPProgram p;
    CoreProgram program;
    CoreSurface s = {0, 130, 12, 132, 8, CORE_VRAM, 0, 0};
    EXPECT(core_alloc(ctx, CORE_VRAM, 12 * 132, 0, &memory));
    EXPECT(core_view(ctx, memory, &s, &result));
    pp_begin(&p);
    pp_emit_r(&p, 0, PP_LDX, 1, 0, 0);
    pp_emit_r(&p, 0, PP_LDY, 2, 0, 0);
    pp_emit(&p, 0, pp_repeat(128));
    pp_emit_r(&p, 0, PP_ADD, 1, 1, 2);
    pp_emit(&p, 0, pp_endrep());
    pp_result(&p, 1);
    EXPECT(pp_end(&p));
    EXPECT(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &program));
    EXPECT(core_bind(ctx, program, &binding));
    return 0;
}

static int submit(CoreContext ctx, CoreJob *job)
{
    CoreFrame frame;
    EXPECT(core_begin(ctx, &frame));
    EXPECT(core_compute(&frame, result, binding, 8));
    EXPECT(core_job_start(&frame, job));
    return 0;
}

static int check_job(CoreContext ctx)
{
    CoreFrame frame, stale;
    CoreJob job;
    EXPECT(core_begin(ctx, &frame));
    EXPECT(core_compute(&frame, result, binding, 8));
    stale = frame;
    EXPECT(core_job_start(&frame, &job));
    int status = core_job_poll(ctx, job);
    if ((status && status != CONS32_DEVICE_PENDING) || frame.token ||
        core_begin(ctx, &frame) != CONS32_DEVICE_BUSY ||
        core_discard(&stale) != CONS32_DEVICE_INVALID ||
        core_release(ctx, memory) != CONS32_DEVICE_BUSY ||
        core_job_dma(ctx, job, 0, 3, data, 0) != CONS32_DEVICE_INVALID ||
        core_job_dma(ctx, job, 0, 4, (uint8_t *)data + 1, 0) != CONS32_DEVICE_INVALID ||
        core_job_finish(ctx, job, 1559, 2, data) != CONS32_DEVICE_INVALID) {
        return __LINE__;
    }
    /* Work on private RAM while the PP owns the frozen working bank. */
    uint32_t start = TimeEdges();
    for (uint32_t i = 0; i < 128; i++) {
        data[i] = i * i;
    }
    uint32_t elapsed = TimeEdges() - start;
    uint32_t n = 0;
    while (status == CONS32_DEVICE_PENDING && n < 10000) {
        n++;
        status = core_job_poll(ctx, job);
    }
    Print("Async CPU work %u us, remaining polls %u\n", elapsed / 16, n);
    if (data[127] != 16129) {
        return __LINE__;
    }
    EXPECT(status);
    EXPECT(core_job_finish(ctx, job, 0, 0, NULL));
    if (core_job_poll(ctx, job) != CONS32_DEVICE_INVALID) {
        return __LINE__;
    }
    return 0;
}

static int sample(CoreContext ctx, uint32_t bytes, uint32_t mode)
{
    CoreJob job;
    CoreStatus info;
    memset(data, 0xa5, sizeof(data));
    uint32_t start = TimeEdges();
    EXPECT(submit(ctx, &job));
    uint32_t launch = TimeEdges() - start;
    EXPECT(core_status(ctx, &info));
    if (info.list_words || info.descriptor_words) {
        Print("Unexpected writes %u %u\n", info.list_words, info.descriptor_words);
        return __LINE__;
    }
    int status;
    do {
        status = core_job_poll(ctx, job);
    } while (status == CONS32_DEVICE_PENDING);
    EXPECT(status);
    uint32_t ready = TimeEdges();
    if (mode == 2) {
        EXPECT(core_job_finish(ctx, job, 3, bytes, data + 1));
    } else {
        EXPECT(core_job_dma(ctx, job, 3, bytes, data + 1, mode));
    }
    uint32_t elapsed = TimeEdges() - ready;
    for (uint32_t i = 0; i < sizeof(data); i++) {
        uint32_t expected = 0xa5;
        if (i >= 4 && i < 4 + bytes) {
            uint32_t j = i - 1;
            expected = (j % 130 + 128 * (j / 130)) & 255;
        }
        if (((uint8_t *)data)[i] != expected) {
            Print("Bad byte %u expected %u got %u\n", i, expected, ((uint8_t *)data)[i]);
            return __LINE__;
        }
    }
    Print("%s %u B launch %u finish %u us\n", mode == 2 ? "CPU" : "DMA",
          bytes, launch / 16, elapsed / 16);
    return 0;
}

/* A short compute list modifies only the prefix of the working bank. */
static int blits(CoreContext ctx, CoreStatus *info)
{
    CoreFrame frame;
    CoreFence fence;
    CoreView page;
    EXPECT(core_backbuffer(ctx, CORE_RASTER_BACK, &page));
    EXPECT(core_begin(ctx, &frame));
    for (uint32_t i = 0; i < 128; i++) {
        CoreRect r = {i * 4, 0, 4, 4};
        EXPECT(draw_fill(&frame, page, r, i, 0));
    }
    EXPECT(core_submit(&frame, &fence));
    EXPECT(core_wait(ctx, fence, CORE_PUBLISHED, 3000));
    EXPECT(core_status(ctx, info));
    return 0;
}

static int alternating(CoreContext ctx)
{
    CoreStatus before, after;
    CoreJob job;
    EXPECT(blits(ctx, &before));
    EXPECT(submit(ctx, &job));
    EXPECT(core_job_finish(ctx, job, 0, 512, data));
    EXPECT(blits(ctx, &after));
    Print("Blit descriptors %u -> %u, list %u -> %u\n",
          before.descriptor_words, after.descriptor_words, before.list_words, after.list_words);
    if (!after.descriptor_words || after.descriptor_words > 64 || after.list_words > 32) {
        return __LINE__;
    }
    return 0;
}

/* A separate benchmark keeps the padded-row and unaligned IO checks small.
 * Reuse the same 64 KiB result shape for every measured prefix. */
static uint32_t buffer[16386];

static int timed_download(CoreContext ctx, uint32_t bytes, bool dma)
{
    CoreJob job;
    buffer[0] = 0x12345678;
    buffer[1 + bytes / 4] = 0x12345678;
    memset(buffer + 1, 0xa5, bytes);
    uint32_t start = TimeEdges();
    EXPECT(submit(ctx, &job));
    int status;
    do {
        status = core_job_poll(ctx, job);
    } while (status == CONS32_DEVICE_PENDING);
    EXPECT(status);
    uint32_t ready = TimeEdges();
    if (dma) {
        EXPECT(core_job_dma(ctx, job, 0, bytes, buffer + 1, 0));
    } else {
        EXPECT(core_job_finish(ctx, job, 0, bytes, buffer + 1));
    }
    uint32_t end = TimeEdges();
    if (buffer[0] != 0x12345678 || buffer[1 + bytes / 4] != 0x12345678) {
        return __LINE__;
    }
    uint8_t *p = (uint8_t *)(buffer + 1);
    for (uint32_t i = 0; i < bytes; i++) {
        if (p[i] != ((i + i / 512) & 255)) {
            return __LINE__;
        }
    }
    Print("%s %u B finish %u total %u ticks\n", dma ? "DMA" : "CPU", bytes, end - ready, end - start);
    return 0;
}

int test_downloads(CoreContext ctx)
{
    static const uint32_t sizes[] = {16, 64, 256, 512, 1024, 4096, 16384, 65536};
    CoreSurface s = {0, 512, 128, 512, 8, CORE_VRAM, 0, 0};
    PPProgram p;
    CoreProgram program;
    EXPECT(core_alloc(ctx, CORE_VRAM, 65536, 0, &memory));
    EXPECT(core_view(ctx, memory, &s, &result));
    pp_begin(&p);
    pp_emit_r(&p, 0, PP_LDX, 1, 0, 0);
    pp_emit_r(&p, 0, PP_LDY, 2, 0, 0);
    pp_emit_r(&p, 0, PP_ADD, 1, 1, 2);
    pp_result(&p, 1);
    EXPECT(pp_end(&p));
    EXPECT(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &program));
    EXPECT(core_bind(ctx, program, &binding));
    for (uint32_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        EXPECT(timed_download(ctx, sizes[i], false));
        EXPECT(timed_download(ctx, sizes[i], true));
    }
    Print("Downloads verified\n");
    return 0;
}

int test_io(CoreContext ctx)
{
    EXPECT(setup(ctx));
    EXPECT(check_job(ctx));
    EXPECT(sample(ctx, 512, 2));
    EXPECT(sample(ctx, 512, 0));
    EXPECT(sample(ctx, 512, 0));
    EXPECT(sample(ctx, 4, 1));
    EXPECT(sample(ctx, 60, 0));
    EXPECT(sample(ctx, 64, 1));
    EXPECT(sample(ctx, 68, 0));
    EXPECT(sample(ctx, 1540, 1));
    EXPECT(alternating(ctx));
    Print("IO async DMA and reuse passed\n");
    return 0;
}
