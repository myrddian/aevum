// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPLIT_PROTECTION_H
#define SPLIT_PROTECTION_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum access_kind { EXECUTE, READ_WORD, WRITE_WORD, READ_BYTE };
enum reason { OK, MISSING, PERMISSION, BUS, FRAME_RANGE };
enum page_bit { VALID = 1, USER_PAGE = 2, WRITABLE = 4, EXECUTABLE = 8 };
enum stage { FREE, LOOKUP, ISSUED, POISONED, TRAPPED };

struct access_request {
    uint32_t pc, next, address;
    enum access_kind kind;
    bool user;
};

// The harness supplies only populated leaves. Host pointers model the
// presence of a table, never an on-wire address or a hardware encoding.
struct page_leaf {
    uint32_t entry[1024];
};

struct gate {
    struct page_leaf *directory[1024];
    uint32_t ram_frames; // Installed main RAM, independent of the active root.
    struct access_request request;
    enum stage stage;
    uint32_t physical;
    unsigned transactions;
    enum reason fault;
    bool discarded;
};

bool gate_start(struct gate *g, struct access_request request);
void gate_tick(struct gate *g, bool drained, bool older_fault);
void gate_reply(struct gate *g, bool bus_error);
void gate_redirect(struct gate *g);
void gate_consume(struct gate *g);
bool gate_switch(struct gate *g, bool drained);

#ifdef __cplusplus
}
#endif
#endif
